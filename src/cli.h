#pragma once

// Commands that need no display, for scripts and agents:
// `multiview lineup` and `multiview status`, each with --json.
bool isCliCommand(int argc, char *argv[]);
int runCli(int argc, char *argv[]);
