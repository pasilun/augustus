#include "fork/holding_advisors.h"

#include "city/culture.h"
#include "city/entertainment.h"
#include "city/festival.h"
#include "city/figures.h"
#include "city/finance.h"
#include "city/gods.h"
#include "city/health.h"
#include "city/houses.h"
#include "city/labor.h"
#include "city/migration.h"
#include "city/population.h"
#include "city/resource.h"
#include "city/sentiment.h"
#include "core/calc.h"
#include "core/lang.h"
#include "scenario/property.h"
#include "translation/translation.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void append(char *buf, size_t size, const char *format, ...)
{
    size_t used = strlen(buf);
    if (used + 1 >= size) {
        return;
    }
    va_list args;
    va_start(args, format);
    vsnprintf(buf + used, size - used, format, args);
    va_end(args);
}

static const char *say(int group, int id)
{
    const uint8_t *text = lang_get_string(group, id);
    return text ? (const char *) text : "";
}

static const char *say_tr(translation_key key)
{
    const uint8_t *text = translation_for(key);
    return text ? (const char *) text : "";
}

static void line(char *buf, size_t size, const char *topic, const char *text)
{
    append(buf, size, "- %s: %s\n", topic, text);
}

// ---- The chief advisor (window/advisor/chief.c) ----

static void chief(char *buf, size_t size)
{
    append(buf, size, "Chief advisor:\n");
    int treasury = city_finance_treasury();
    int last_year = city_finance_overview_last_year()->balance;
    if (treasury > last_year) {
        append(buf, size, "- Finance: %s %d Dn\n", say(61, 15), treasury - last_year);
    } else if (treasury < last_year) {
        append(buf, size, "- Finance: %s %d Dn\n", say(61, 16), last_year - treasury);
    } else {
        line(buf, size, "Finance", say(61, 17));
    }

    if (city_figures_total_invading_enemies() > 3) {
        line(buf, size, "Migration", say(61, 79));
    } else if (city_migration_newcomers() >= 5 || city_migration_percentage() >= 80) {
        line(buf, size, "Migration", say(61, 25));
    } else if (city_migration_no_room_for_immigrants()) {
        line(buf, size, "Migration", say(61, 18));
    } else {
        int id = 0;
        switch (city_migration_no_immigration_cause()) {
            case NO_IMMIGRATION_LOW_WAGES: id = 19; break;
            case NO_IMMIGRATION_NO_JOBS: id = 20; break;
            case NO_IMMIGRATION_NO_FOOD: id = 21; break;
            case NO_IMMIGRATION_HIGH_TAXES: id = 22; break;
            case NO_IMMIGRATION_MANY_TENTS: id = 70; break;
            case NO_IMMIGRATION_LOW_MOOD: id = 71; break;
            case NO_IMMIGRATION_SQUALOR: line(buf, size, "Migration", say_tr(TR_ADVISOR_CHIEF_NO_IMMIGRATION_SQUALOR));
                break;
            default: break;
        }
        if (id) {
            line(buf, size, "Migration", say(61, id));
        }
    }

    int room = city_population_open_housing_capacity();
    if (room) {
        append(buf, size, "- Housing: %s %d\n", say_tr(TR_ADVISOR_HOUSING_ROOM), room);
    } else {
        line(buf, size, "Housing", say_tr(TR_ADVISOR_HOUSING_NO_ROOM));
    }

    if (scenario_property_rome_supplies_wheat()) {
        line(buf, size, "Food", say(61, 26));
    } else {
        int months = city_resource_food_supply_months();
        if (months > 0) {
            append(buf, size, "- Food stocks: %s %d months\n", say(61, 28), months);
        } else {
            line(buf, size, "Food stocks", say(61, 27));
        }
        int pct = city_resource_food_percentage_produced();
        int id = pct > 150 ? 63 : pct > 105 ? 64 : pct > 95 ? 65 : pct > 75 ? 66 : pct > 30 ? 67 : pct > 0 ? 68 : 69;
        line(buf, size, "Food production", say(61, id));
    }

    int crime = city_figures_rioters() ? 33 : city_figures_criminals() > 10 ? 32 : city_figures_criminals() ? 31 :
        (city_figures_protesters() || city_sentiment_crime_cooldown()) ? 30 : 29;
    line(buf, size, "Crime", say(61, crime));
    line(buf, size, "Health", say(56, city_health() / 10 + 27));

    house_demands *demands = city_houses_demands();
    line(buf, size, "Education", say(61, demands->education == 1 ? 39 : demands->education == 2 ? 40 :
        demands->education == 3 ? 41 : 42));
    line(buf, size, "Religion", say(61, demands->religion == 1 ? 46 : demands->religion == 2 ? 47 :
        demands->religion == 3 ? 48 : 49));
    line(buf, size, "Entertainment", say(61, demands->entertainment == 1 ? 43 : demands->entertainment == 2 ? 44 :
        45));
    int sentiment = city_sentiment();
    line(buf, size, "Mood", say(61, sentiment <= 0 ? 50 : sentiment >= 100 ? 61 : sentiment / 10 + 51));

    int population = city_population();
    translation_key water;
    if (calc_percentage(city_health_get_population_with_water_access(), population) > 50) {
        water = TR_ADVISOR_CHIEF_CLEAN_WATER;
    } else if (calc_percentage(city_health_get_population_with_latrines_access(), population) > 50 &&
        calc_percentage(city_health_get_population_with_well_access(), population) > 50) {
        water = TR_ADVISOR_CHIEF_LATRINE_AND_WELL;
    } else if (calc_percentage(city_health_get_population_with_well_access(), population) > 50) {
        water = TR_ADVISOR_CHIEF_WELL_WATER;
    } else {
        water = TR_ADVISOR_CHIEF_NO_WATER;
    }
    line(buf, size, "Water", say_tr(water));
}

// ---- The labour advisor (window/advisor/labor.c) ----

static void labour(char *buf, size_t size)
{
    append(buf, size, "Labour advisor (sector: priority, workers needed, workers they have):\n");
    for (int i = 0; i < 9; i++) {
        const labor_category_data *cat = city_labor_category(i);
        append(buf, size, "- %s: %s, need %d, have %d%s\n", say(50, i + 1),
            cat->priority ? "priority" : "no priority", cat->workers_needed, cat->workers_allocated,
            cat->workers_allocated < cat->workers_needed ? "  <- SHORT" : "");
    }
    append(buf, size, "- %d employed, %d unemployed (%d%%); wages %d Dn, Rome pays %d.\n",
        city_labor_workers_employed(), city_labor_workers_unemployed(), city_labor_unemployment_percentage(),
        city_labor_wages(), city_labor_wages_rome());
}

// ---- The other advisors' advice (window/advisor/*.c) ----

static int education_advice(void)
{
    const house_demands *demands = city_houses_demands();
    if (demands->education == 1) {
        return demands->requiring.school ? 1 : 0;
    } else if (demands->education == 2) {
        return demands->requiring.library ? 3 : 2;
    } else if (demands->education == 3) {
        return 4;
    }
    int school = city_culture_coverage_school();
    int academy = city_culture_coverage_academy();
    int library = city_culture_coverage_library();
    if (!demands->requiring.school) {
        return 5;
    } else if (!demands->requiring.library) {
        return school >= 100 && academy >= 100 ? 6 : school <= academy ? 7 : 8;
    }
    if (school >= 100 && academy >= 100 && library >= 100) {
        return 6;
    } else if (school <= academy && school <= library) {
        return 7;
    } else if (academy <= school && academy <= library) {
        return 8;
    } else if (library <= school && library <= academy) {
        return 9;
    }
    return 6;
}

static int health_advice(void)
{
    house_demands *demands = city_houses_demands();
    switch (demands->health) {
        case 1: return demands->requiring.bathhouse ? 1 : 0;
        case 2: return demands->requiring.barber ? 3 : 2;
        case 3: return demands->requiring.clinic ? 5 : 4;
        case 4: return 6;
        default: return 7;
    }
}

static int entertainment_advice(void)
{
    const house_demands *demands = city_houses_demands();
    if (demands->missing.entertainment > demands->missing.more_entertainment) {
        return 3;
    } else if (!demands->missing.more_entertainment) {
        return city_culture_average_entertainment() ? 1 : 0;
    } else if (city_entertainment_venue_needing_shows()) {
        return 3 + city_entertainment_venue_needing_shows();
    }
    return 2;
}

static int religion_advice(void)
{
    int least_happy = city_god_least_happy();
    const house_demands *demands = city_houses_demands();
    if (least_happy >= 0 && city_god_wrath_bolts(least_happy) > 4) {
        return 6 + least_happy;
    } else if (demands->religion == 1) {
        return demands->requiring.religion ? 1 : 0;
    } else if (demands->religion == 2) {
        return 2;
    } else if (demands->religion == 3) {
        return 3;
    } else if (!demands->requiring.religion) {
        return 4;
    } else if (least_happy >= 0) {
        return 6 + least_happy;
    }
    return 5;
}

static int festival_advice(void)
{
    int months = city_festival_months_since_last();
    return months <= 1 ? 0 : months <= 6 ? 1 : months <= 12 ? 2 : months <= 18 ? 3 : months <= 24 ? 4 :
        months <= 30 ? 5 : 6;
}

void holding_advisors_report(char *buf, size_t size)
{
    append(buf, size, "\nTHE ADVISORS' REPORTS, as the player reads them:\n");
    chief(buf, size);
    labour(buf, size);
    append(buf, size, "Other advisors:\n");
    line(buf, size, "Health advisor", say(56, 7 + health_advice()));
    line(buf, size, "Education advisor", say(57, 22 + education_advice()));
    line(buf, size, "Entertainment advisor", say(58, 7 + entertainment_advice()));
    line(buf, size, "Religion advisor", say(59, 21 + religion_advice()));
    line(buf, size, "Festivals", say(58, 18 + festival_advice()));
}

// ---- One advisor screen at a time, for the governor's look loop (screens.c) ----

static const char *GOD_NAMES[] = { "Ceres", "Neptune", "Mercury", "Mars", "Venus" };

int holding_advisors_screen(const char *name, char *buf, size_t size)
{
    if (strcmp(name, "chief") == 0) {
        chief(buf, size);
    } else if (strcmp(name, "labour") == 0) {
        labour(buf, size);
    } else if (strcmp(name, "health") == 0) {
        append(buf, size, "Health advisor: city health %d/100.\n", city_health());
        line(buf, size, "Advice", say(56, 7 + health_advice()));
        int population = city_population();
        append(buf, size, "- People reached: doctor %d, barber %d, bathhouse %d of %d; hospital coverage %d%%.\n",
            city_health_get_population_with_clinic_access(), city_health_get_population_with_barber_access(),
            city_health_get_population_with_baths_access(), population, city_culture_coverage_hospital());
    } else if (strcmp(name, "education") == 0) {
        append(buf, size, "Education advisor: %d of school age, %d of academy age.\n", city_population_school_age(),
            city_population_academy_age());
        line(buf, size, "Advice", say(57, 22 + education_advice()));
        append(buf, size, "- Coverage: school %d%%, library %d%%, academy %d%%.\n", city_culture_coverage_school(),
            city_culture_coverage_library(), city_culture_coverage_academy());
    } else if (strcmp(name, "entertainment") == 0) {
        append(buf, size, "Entertainment advisor:\n");
        line(buf, size, "Advice", say(58, 7 + entertainment_advice()));
        append(buf, size, "- Coverage: theater %d%%, amphitheater %d%%, colosseum %d%%, hippodrome %d%%. Shows: "
            "theater %d, amphitheater %d, colosseum %d, hippodrome %d.\n", city_culture_coverage_theater(),
            city_culture_coverage_amphitheater(), city_culture_coverage_colosseum(),
            city_culture_coverage_hippodrome(), city_entertainment_theater_shows(),
            city_entertainment_amphitheater_shows(), city_entertainment_colosseum_shows(),
            city_entertainment_hippodrome_shows());
        line(buf, size, "Festivals", say(58, 18 + festival_advice()));
    } else if (strcmp(name, "religion") == 0) {
        append(buf, size, "Religion advisor:\n");
        line(buf, size, "Advice", say(59, 21 + religion_advice()));
        for (int god = 0; god < 5; god++) {
            append(buf, size, "- %s: mood %d/100, coverage %d%%, wrath bolts %d, %d months since a festival.\n",
                GOD_NAMES[god], city_god_happiness(god), city_culture_coverage_religion(god),
                city_god_wrath_bolts(god), city_god_months_since_festival(god));
        }
        line(buf, size, "Festivals", say(58, 18 + festival_advice()));
    } else {
        return 0;
    }
    return 1;
}
