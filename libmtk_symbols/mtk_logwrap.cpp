#include <logwrap/logwrap.h>

extern "C" int android_fork_execvp_ext(int argc, char* argv[], int* status,
                                       bool ignore_int_quit, int log_target,
                                       bool abbreviated, char* file_path) {
    return logwrap_fork_execvp(argc, argv, status, ignore_int_quit,
                               log_target, abbreviated, file_path);
}
