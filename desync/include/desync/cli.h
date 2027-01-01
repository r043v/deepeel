// cli.h: the subcommands of the `desync` tool, for a program that offers them under its own name (deepeel desync ...).
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int dp_desync_main(int argc, char **argv);   // argv[0] is ignored, argv[1] the subcommand or the first capture; returns the exit code
int dp_desync_compare_cmd(int argc, char **argv);   // desync A.dsy B.dsy [options]
int dp_desync_explain(int argc, char **argv);   // below: argv[0] is the subcommand's first argument
int dp_desync_first(int argc, char **argv);
int dp_desync_timeline(int argc, char **argv);
int dp_desync_align(int argc, char **argv);
int dp_desync_cyclediff(int argc, char **argv);
int dp_desync_evdiff(int argc, char **argv);
int dp_desync_syncpoints(int argc, char **argv);
int dp_desync_audible(int argc, char **argv);
int dp_desync_dedup(int argc, char **argv);
int dp_desync_romcopy(int argc, char **argv);
int dp_desync_costs(int argc, char **argv);
int dp_desync_info(int argc, char **argv);
int dp_desync_hashdiff(int argc, char **argv);
int dp_desync_phase(int argc, char **argv);
int dp_desync_timing(int argc, char **argv);
int dp_desync_tracecmp(int argc, char **argv);
int dp_desync_ports(int argc, char **argv);
int dp_desync_log(int argc, char **argv);
int dp_desync_hw(int argc, char **argv);
int dp_desync_spins(int argc, char **argv);
int dp_desync_slips(int argc, char **argv);
int dp_desync_screens(int argc, char **argv);
int dp_desync_picdiff(int argc, char **argv);
int dp_desync_blink(int argc, char **argv);
int dp_desync_ng_events(int argc, char **argv);
int dp_desync_ingest(int argc, char **argv);
#ifdef __cplusplus
}
#endif
