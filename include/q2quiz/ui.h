#ifndef Q2QUIZ_UI_H
#define Q2QUIZ_UI_H
#include "library.h"
typedef enum { UI_MENU, UI_QUESTION, UI_FEEDBACK, UI_RESULT, UI_ERROR, UI_SYNC_CONSENT, UI_SYNC_RUNNING, UI_SYNC_RESULT, UI_SETTINGS, UI_SCORES, UI_DAILY, UI_ACHIEVEMENTS, UI_PACKS, UI_PACK_CONFIRM, UI_PACK_WORK, UI_PACK_RESULT, UI_PACK_DOWNLOAD, UI_PRACTICE, UI_SURVIVAL, UI_REVIEW, UI_MULTIPLAYER, UI_HANDOFF, UI_HOME, UI_ABOUT } qz_view;
typedef enum { QZ_NORMAL, QZ_EASY, QZ_HARD } qz_difficulty;
typedef enum { QZ_MULTIPLE, QZ_SPELL, QZ_MISSING, QZ_SCRAMBLE, QZ_BOOLEAN } qz_format;
#define QZ_HOME_COUNT 5
#define QZ_SETTINGS_COUNT 7
#define QZ_MENU_COUNT 23
#define QZ_MAX_SKIPS 64
#define QZ_KEYS "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 -'&.?!"
typedef struct {
    qz_catalog *catalog; qz_rng rng; qz_session session; qz_question question;
    uint64_t ids[QZ_MAX_ROUND+QZ_MAX_SKIPS]; size_t count, seen_count; qz_view view;
    unsigned selected, menu, elapsed, started, practice_row;
    int media_wait; int wheel, quit, practice;
    qz_kind kind; char message[128];
    qz_format format; unsigned duration, cursor, typed_len, truth_choice;
    char typed[97], clue[29];
    unsigned keyboard, keyboard_page, settings_row, round_length;
    qz_difficulty difficulty;
    unsigned variety, score_row;
    unsigned day, daily_row, daily_done;
    int daily, daily_available, survival;
    unsigned lives;
    int multiplayer,replay,score_survival;
    unsigned player,player_points[2],player_correct[2],result_row,review_row;
    unsigned history_count,replay_pos;
    struct { qz_question question; unsigned answered,correct; char response[QZ_TEXT]; } history[QZ_MAX_ROUND];
    qz_kind daily_kind;
    unsigned daily_points, daily_correct;
    unsigned sound, soundtrack, feedback_at, previous_score;
    unsigned achievement_row, peak_streak, typed_correct;
    unsigned pack_slot, active_pack, pack_row, pack_movies, pack_tv, pack_other, pack_bytes, download_bytes;
    int download_validating, download_cancel, download_connecting;
    int pack_action, pack_staged;
    /* Quick Play ("Start Game"): every question type, shuffled. mix_off holds
     * types that had nothing to ask this round; mix_last avoids repeats. */
    int mix; unsigned mix_off; qz_kind mix_last; unsigned home_row, about_page;

} qz_ui;
void qz_ui_daily_date(qz_ui *u,unsigned day);
unsigned qz_ui_key_count(const qz_ui *u);
void qz_ui_key_label(const qz_ui *u,unsigned key,char out[8]);
void qz_ui_format(qz_ui *u,qz_format format);
/* Name That Song, Artist and Album show only the first letter of each word of
 * every option while the clip plays, so reading the tiles cannot give it away. */
int qz_ui_hidden_choices(const qz_ui *u);
/* At most this many letters show: long titles would otherwise spell themselves out. */
#define QZ_HINT_LETTERS 2
void qz_ui_hint(const char *in,char *out,size_t size);
void qz_ui_init(qz_ui *u,qz_catalog *catalog,uint64_t seed);
void qz_ui_input(qz_ui *u,const char *message,unsigned now);
void qz_ui_skip(qz_ui *u,unsigned now);
void qz_ui_media_ready(qz_ui *u,unsigned now);
void qz_ui_tick(qz_ui *u,unsigned now);
#endif
