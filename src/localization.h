#pragma once
#include <stdint.h>

enum Language {
    LANG_IT = 0,
    LANG_EN = 1,
    LANG_COUNT = 2
};

enum StringId {
    STR_TITLE_SUBTITLE = 0,
    STR_MENU_NEW_CITY,
    STR_MENU_SCENARIOS,
    STR_MENU_CLASSIC,
    STR_MENU_LOAD_SAVE,
    STR_MENU_OPTIONS,
    STR_MENU_RESUME,
    STR_MENU_SAVE_CITY,
    STR_MENU_BUDGET,
    STR_MENU_EVAL,
    STR_MENU_GRAPHS,
    STR_MENU_DISASTERS,
    STR_MENU_GENERATE_MAP,
    STR_MENU_BACK_TITLE,
    STR_MENU_EXIT,

    STR_HUD_FUNDS,
    STR_HUD_POP,
    STR_HUD_YEAR,
    STR_HUD_SPEED_PAUSE,
    STR_HUD_NO_POWER,
    STR_HUD_POWER_OK,
    STR_HUD_COST,
    STR_HUD_FREE,

    STR_CAT_ZONES,
    STR_CAT_TRANSPORT,
    STR_CAT_CIVIC,
    STR_CAT_ENERGY,
    STR_CAT_TERRAIN,

    STR_CAM_DIORAMA,
    STR_CAM_ISO,
    STR_CAM_TOPDOWN,
    STR_CAM_CINEMATIC,

    STR_TIME_AUTO,
    STR_TIME_DAY,
    STR_TIME_SUNSET,
    STR_TIME_NIGHT,

    STR_OVL_NONE,
    STR_OVL_POWER,
    STR_OVL_POP,
    STR_OVL_VALUE,
    STR_OVL_CRIME,
    STR_OVL_POLLUTION,
    STR_OVL_TRAFFIC,
    STR_OVL_FIRE,
    STR_OVL_POLICE,
    STR_OVL_GROWTH,

    STR_BUDGET_TITLE,
    STR_BUDGET_TAX,
    STR_BUDGET_TAX_REV,
    STR_BUDGET_ROAD,
    STR_BUDGET_FIRE,
    STR_BUDGET_POLICE,
    STR_BUDGET_NET,
    STR_BUDGET_PROJECTED,
    STR_BUDGET_CURRENT,
    STR_BUDGET_HINT,

    STR_EVAL_TITLE,
    STR_EVAL_APPROVAL,
    STR_EVAL_CLASS,
    STR_EVAL_POP,
    STR_EVAL_GROWTH,
    STR_EVAL_VALUE,
    STR_EVAL_SCORE,
    STR_EVAL_PROBLEMS,
    STR_EVAL_GOOD_JOB,
    STR_EVAL_NO_JOB,

    STR_GRAPH_TITLE,
    STR_GRAPH_10Y,
    STR_GRAPH_120Y,
    STR_GRAPH_RES,
    STR_GRAPH_COM,
    STR_GRAPH_IND,
    STR_GRAPH_MONEY,
    STR_GRAPH_CRIME,
    STR_GRAPH_POLL,

    STR_QUERY_TITLE,
    STR_QUERY_TILE,
    STR_QUERY_ZONE,
    STR_QUERY_POWER,
    STR_QUERY_DENSITY,
    STR_QUERY_VALUE,
    STR_QUERY_CRIME,
    STR_QUERY_POLL,
    STR_QUERY_GROWTH,
    STR_QUERY_TRAFFIC,

    STR_DIS_TITLE,
    STR_DIS_FIRE,
    STR_DIS_FLOOD,
    STR_DIS_TORNADO,
    STR_DIS_QUAKE,
    STR_DIS_MONSTER,
    STR_DIS_MELTDOWN,

    STR_OPT_TITLE,
    STR_OPT_LANG,
    STR_OPT_TIME,
    STR_OPT_CAM,
    STR_OPT_AUTO_BUDGET,
    STR_OPT_AUTO_DOZE,
    STR_OPT_AUTO_DISASTER,
    STR_OPT_SFX_VOL,
    STR_OPT_MUSIC_VOL,
    STR_OPT_INVERT_CAM,
    STR_OPT_ON,
    STR_OPT_OFF,

    STR_SAVE_TITLE,
    STR_LOAD_TITLE,
    STR_SAVE_SLOT,
    STR_SAVE_EMPTY,
    STR_SAVE_OK,
    STR_SAVE_ERR,
    STR_LOAD_OK,
    STR_LOAD_ERR,

    STR_NEW_DIFFICULTY,
    STR_DIFF_EASY,
    STR_DIFF_MED,
    STR_DIFF_HARD,
    STR_NEW_REGEN,
    STR_NEW_START,

    STR_HINT_MAIN,
    STR_HINT_MENU,
    STR_HINT_BACK,
    STR_SCENARIO_GOAL,
    STR_CITY_DEV,
    STR_COUNT
};

const char *loc_str(Language lang, StringId id);
const char *loc_month(Language lang, int month0_11);
const char *loc_tool_name(Language lang, int tool_id);
const char *loc_tool_desc(Language lang, int tool_id);
const char *loc_city_class(Language lang, int cls);
const char *loc_problem_name(Language lang, int prob);
const char *loc_density_name(Language lang, int level);
const char *loc_value_name(Language lang, int level);
const char *loc_crime_name(Language lang, int level);
const char *loc_poll_name(Language lang, int level);
const char *loc_growth_name(Language lang, int level);
const char *loc_overlay_name(Language lang, int ovl);
const char *loc_message(Language lang, int msg_num);
const char *loc_scenario_desc(Language lang, int scenario_id);
const char *loc_tile_kind_name(Language lang, int tile_id);
