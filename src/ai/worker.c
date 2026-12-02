#include "ai/worker.h"

#include "ai/roles.h"

#ifdef _MSC_VER

// No pthreads on MSVC; the fork does not support Windows, so the AI simply stays off there
ai_worker *ai_worker_create(ai_log *log) { (void) log; return 0; }
void ai_worker_set_provider(ai_worker *worker, const char *role, ai_provider *provider) { (void) worker; (void) role; (void) provider; }
unsigned int ai_worker_submit(ai_worker *worker, const ai_request *req) { (void) worker; (void) req; return 0; }
int ai_worker_poll(ai_worker *worker, unsigned int *ticket, ai_response *resp) { (void) worker; (void) ticket; (void) resp; return 0; }
int ai_worker_busy(ai_worker *worker) { (void) worker; return 0; }
int ai_worker_wait_idle(ai_worker *worker, int timeout_ms) { (void) worker; (void) timeout_ms; return 1; }
void ai_worker_destroy(ai_worker *worker) { (void) worker; }

#else

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct job {
    unsigned int ticket;
    ai_request req;
    ai_response resp;
    struct job *next;
} job;

typedef struct {
    job *head;
    job *tail;
} job_queue;

struct ai_worker {
    pthread_t thread;
    pthread_mutex_t lock;
    pthread_cond_t wake;
    pthread_cond_t idle;
    int stop;
    int running;            /**< A job is executing outside the lock */
    unsigned int next_ticket;
    job_queue pending;
    job_queue done;
    ai_log *log;
    ai_provider *fallback;
    struct {
        char role[AI_ROLE_LENGTH];
        ai_provider *provider;
    } providers[AI_MAX_ROLES];
};

static void queue_push(job_queue *queue, job *item)
{
    item->next = 0;
    if (queue->tail) {
        queue->tail->next = item;
    } else {
        queue->head = item;
    }
    queue->tail = item;
}

static job *queue_pop(job_queue *queue)
{
    job *item = queue->head;
    if (item) {
        queue->head = item->next;
        if (!queue->head) {
            queue->tail = 0;
        }
    }
    return item;
}

static void free_job(job *item)
{
    ai_request_free(&item->req);
    ai_response_free(&item->resp);
    free(item);
}

static ai_provider *provider_for(ai_worker *worker, const char *role)
{
    for (int i = 0; i < AI_MAX_ROLES; i++) {
        if (worker->providers[i].provider && strcmp(worker->providers[i].role, role) == 0) {
            return worker->providers[i].provider;
        }
    }
    return worker->fallback;
}

static void *run(void *arg)
{
    ai_worker *worker = arg;
    pthread_mutex_lock(&worker->lock);
    while (!worker->stop) {
        job *item = queue_pop(&worker->pending);
        if (!item) {
            pthread_cond_broadcast(&worker->idle);
            pthread_cond_wait(&worker->wake, &worker->lock);
            continue;
        }
        ai_provider *provider = provider_for(worker, item->req.role);
        worker->running = 1;
        pthread_mutex_unlock(&worker->lock);

        if (provider) {
            ai_provider_execute(provider, &item->req, &item->resp);
        } else {
            ai_response_init(&item->resp);
            ai_response_set_error(&item->resp, "no provider for this role");
        }
        if (worker->log) {
            ai_log_write(worker->log, &item->req, &item->resp, provider ? provider->name : "none");
        }

        pthread_mutex_lock(&worker->lock);
        worker->running = 0;
        queue_push(&worker->done, item);
    }
    pthread_cond_broadcast(&worker->idle);
    pthread_mutex_unlock(&worker->lock);
    return 0;
}

ai_worker *ai_worker_create(ai_log *log)
{
    ai_worker *worker = calloc(1, sizeof(ai_worker));
    if (!worker) {
        return 0;
    }
    worker->log = log;
    worker->next_ticket = 1;
    pthread_mutex_init(&worker->lock, 0);
    pthread_cond_init(&worker->wake, 0);
    pthread_cond_init(&worker->idle, 0);
    if (pthread_create(&worker->thread, 0, run, worker) != 0) {
        pthread_cond_destroy(&worker->idle);
        pthread_cond_destroy(&worker->wake);
        pthread_mutex_destroy(&worker->lock);
        free(worker);
        return 0;
    }
    return worker;
}

void ai_worker_set_provider(ai_worker *worker, const char *role, ai_provider *provider)
{
    pthread_mutex_lock(&worker->lock);
    if (!role) {
        worker->fallback = provider;
    } else {
        int slot = -1;
        for (int i = 0; i < AI_MAX_ROLES; i++) {
            if (worker->providers[i].provider && strcmp(worker->providers[i].role, role) == 0) {
                slot = i;
                break;
            }
            if (slot < 0 && !worker->providers[i].provider) {
                slot = i;
            }
        }
        if (slot >= 0) {
            strncpy(worker->providers[slot].role, role, AI_ROLE_LENGTH - 1);
            worker->providers[slot].role[AI_ROLE_LENGTH - 1] = 0;
            worker->providers[slot].provider = provider;
        }
    }
    pthread_mutex_unlock(&worker->lock);
}

unsigned int ai_worker_submit(ai_worker *worker, const ai_request *req)
{
    job *item = calloc(1, sizeof(job));
    if (!item) {
        return 0;
    }
    if (!ai_request_copy(&item->req, req)) {
        free(item);
        return 0;
    }
    ai_response_init(&item->resp);
    pthread_mutex_lock(&worker->lock);
    item->ticket = worker->next_ticket++;
    if (!worker->next_ticket) {
        worker->next_ticket = 1;
    }
    unsigned int ticket = item->ticket;
    queue_push(&worker->pending, item);
    pthread_cond_signal(&worker->wake);
    pthread_mutex_unlock(&worker->lock);
    return ticket;
}

int ai_worker_poll(ai_worker *worker, unsigned int *ticket, ai_response *resp)
{
    pthread_mutex_lock(&worker->lock);
    job *item = queue_pop(&worker->done);
    pthread_mutex_unlock(&worker->lock);
    if (!item) {
        return 0;
    }
    *ticket = item->ticket;
    *resp = item->resp;                 // hand over ownership of the text
    ai_response_init(&item->resp);
    free_job(item);
    return 1;
}

int ai_worker_busy(ai_worker *worker)
{
    pthread_mutex_lock(&worker->lock);
    int busy = worker->running;
    for (job *item = worker->pending.head; item; item = item->next) {
        busy++;
    }
    pthread_mutex_unlock(&worker->lock);
    return busy;
}

int ai_worker_wait_idle(ai_worker *worker, int timeout_ms)
{
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += timeout_ms / 1000;
    deadline.tv_nsec += (long) (timeout_ms % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }
    pthread_mutex_lock(&worker->lock);
    int result = 0;
    while ((worker->running || worker->pending.head) && result != ETIMEDOUT) {
        result = pthread_cond_timedwait(&worker->idle, &worker->lock, &deadline);
    }
    int idle = !worker->running && !worker->pending.head;
    pthread_mutex_unlock(&worker->lock);
    return idle;
}

void ai_worker_destroy(ai_worker *worker)
{
    if (!worker) {
        return;
    }
    pthread_mutex_lock(&worker->lock);
    worker->stop = 1;
    pthread_cond_signal(&worker->wake);
    pthread_mutex_unlock(&worker->lock);
    pthread_join(worker->thread, 0);
    job *item;
    while ((item = queue_pop(&worker->pending)) != 0) {
        free_job(item);
    }
    while ((item = queue_pop(&worker->done)) != 0) {
        free_job(item);
    }
    pthread_cond_destroy(&worker->idle);
    pthread_cond_destroy(&worker->wake);
    pthread_mutex_destroy(&worker->lock);
    free(worker);
}

#endif // _MSC_VER
