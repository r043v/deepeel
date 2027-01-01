// camp_script.h: scripted window commands for reproducible measures and tests, from DEEPEEL_CAMPAIGN_SCRIPT=FILE.
// One command per line, "SECONDS COMMAND [ARGS]", in increasing time, seconds counted from the campaign's start:
//   resize W H | tile N (click the Nth tile of the grid) | button (the play button) | key NAME (an SDL key name) | click X Y (canvas pixels) | close
#ifndef DP_CAMP_SCRIPT_H
#define DP_CAMP_SCRIPT_H
#include <stddef.h>

enum { CAMP_CMD_RESIZE, CAMP_CMD_TILE, CAMP_CMD_KEY, CAMP_CMD_CLOSE, CAMP_CMD_BUTTON, CAMP_CMD_CLICK, CAMP_CMD_KINDS };
typedef struct { double at; int kind, a, b; char name[32]; } CampCommand;
typedef struct { CampCommand cmd[64]; size_t n, next; double start_ms; } CampScript;

void dp_script_load(CampScript *s);                    // no variable, no file: an empty script
int dp_script_due(const CampScript *s, CampCommand *out);   // the next command, once its time has come
void dp_script_done(CampScript *s);                    // only then is the next one due: a command may wait for its target
const char *dp_script_name(int kind);
#endif
