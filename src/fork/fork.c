#include "fork/fork.h"

#include "core/log.h"
#include "fork/meta.h"
#include "fork/save_ext.h"
#include "fork/version.h"

void fork_init(void)
{
    static int initialized;
    if (initialized) {
        return;
    }
    initialized = 1;
    fork_meta_register();
    log_info("Empire fork initialized", FORK_VERSION, 0);
}

void fork_new_game(void)
{
    fork_save_ext_reset_all();
}
