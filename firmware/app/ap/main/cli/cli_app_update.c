// ap_cmd update                 what is known
// ap_cmd update check [url]     look for a new version now; url of an update.txt
// ap_cmd update install
#include <string.h>
#include <components/log.h>
#include "cli.h"
#include "common.h"
#include "cli_app_global.h"
#include "update.h"

static void _cmd(char *out, int len, int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "check") == 0) {
        update_check(argc > 2 ? argv[2] : NULL);
    } else if (argc > 1 && strcmp(argv[1], "install") == 0) {
        const char *why = update_install();
        CLI_LOGI("%s\n", why ? why : "ok");
    }
    update_t u = update_get();
    CLI_LOGI("update: this is %s, new '%s', state %d, %d %%, offer %d\n", USER_AGENT_VER, u.version, u.state, u.percent, u.offer);
}

int cli_app_update_init(void)
{
    static const struct cli_command cmd[] = {{"update", "update [check [url]|install]", _cmd}};
    return cli_register_commands(cmd, 1);
}
