// select.h: one selector for everything desync can switch on or off — captured domains, logged event kinds, diffed domains.
// A platform declares each item ONCE with a name, a list of classes and a relevance level (a logger's severity: the higher, the
// more important to keep); the user picks items with a rule list, like CSS selectors:
//
//   NAME         that item                    .cd           every item of class "cd"
//   #notice      every item of level >= notice (trace < debug < info < notice < warn < error; digits 0-5 also work)
//   *            every item                   -TERM         exclude what TERM selects (applied after the inclusions)
//   TERM@8500-8620   the term holds only for those frames (either bound may be left out: @8500-, @-100)
//
// "wram,.video@8500-8620" keeps wram always and the video class for those frames; "#info,-.sound" keeps everything of level
// info or higher except sound.  A rule list that is NULL or empty selects everything; a list made only of exclusions starts from everything.
#ifndef DP_SELECT_H
#define DP_SELECT_H
#include <stdint.h>
enum { DP_LV_TRACE, DP_LV_DEBUG, DP_LV_INFO, DP_LV_NOTICE, DP_LV_WARN, DP_LV_ERROR };
int dp_sel_level(const char *text, int dflt);        // "notice" or "3"; dflt when unknown
const char *dp_sel_level_name(int level);
// 1 when the item is selected on that frame.  `classes` is a comma list (may be NULL).
int dp_sel_match(const char *rules, const char *name, const char *classes, int level, uint64_t frame);
// Registry of the platform's domain declarations, for callers that only know a domain's name (the capture writer, offline tools).
void dp_sel_tag(const char *name, const char *classes, int level);
int dp_sel_lookup(const char *name, const char **classes, int *level);       // 0 when the name was never tagged (then: no class, level info)
int dp_sel_domain(const char *rules, const char *name, uint64_t frame);      // dp_sel_match with the registry's tags
int dp_sel_tags_load(const char *map_path);                                  // read the "#tag" lines a capture's .map sidecar carries
unsigned dp_sel_names(const char *rules, const char **out, unsigned max);    // tagged names a rule list selects (offline expansion)
#endif
