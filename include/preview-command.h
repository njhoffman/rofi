#ifndef ROFI_PREVIEW_COMMAND_H
#define ROFI_PREVIEW_COMMAND_H

#include <glib.h>

/**
 * @defgroup PREVIEWCOMMAND PreviewCommand
 * @ingroup HELPERS
 *
 * Run a shell command in the background and collect its output, for the
 * preview-text widget.
 * @{
 */

/** The output size above which a preview command is stopped. */
#define PREVIEW_COMMAND_MAX_OUTPUT (64 * 1024)

/** A running preview command. */
typedef struct PreviewCommand PreviewCommand;

/**
 * @param output The command's output (stdout and stderr), nul terminated.
 * @param len The length of output in bytes.
 * @param truncated TRUE when the output hit PREVIEW_COMMAND_MAX_OUTPUT and
 * the command was stopped.
 * @param data The data passed to preview_command_run().
 *
 * Called once a preview command finished, unless it was cancelled.
 */
typedef void (*PreviewCommandDone)(const char *output, gsize len,
                                   gboolean truncated, void *data);

/**
 * @param cmd The command, run with `sh -c`.
 * @param done Called with the output once the command closes its output.
 * @param data Passed to done.
 *
 * Start cmd with stdin from /dev/null and stdout and stderr read together.
 * When it cannot start, done is called (from the main loop) with the error.
 *
 * @returns the running command; it frees itself after done ran, or on
 * preview_command_cancel().
 */
PreviewCommand *preview_command_run(const char *cmd, PreviewCommandDone done,
                                    void *data);

/**
 * @param pc The command to stop, or NULL.
 *
 * Kill the command and drop its output: done is not called.
 */
void preview_command_cancel(PreviewCommand *pc);

/** @} */
#endif // ROFI_PREVIEW_COMMAND_H
