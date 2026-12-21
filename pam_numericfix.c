/*
 * File: pam_numericfix.c
 * Author: Mahmoud RIZK
 * Date: 2026-12-21
 * Description: middleman to intervene between the session launching and systemd verification, without patching or changing the systemd. This will take the numeric username, add a string prefix to it, copy its information, and finally create a pseudo account in the /etc/passwd.
 */
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <pwd.h>
#include <limits.h>
#include <security/pam_ext.h>
#include <security/pam_modules.h>
#include <shadow.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <unistd.h>

#define PASSWD_PATH "/etc/passwd"
#define PREFIX "mfixur"

static bool is_all_digits(const char *s) {
    if (s == NULL || *s == '\0') {
        return false;
    }
    for (const unsigned char *p = (const unsigned char *)s; *p != '\0'; p++) {
        if (!isdigit(*p)) {
            return false;
        }
    }
    return true;
}

static bool passwd_user_exists(const char *name) {
    FILE *fp = fopen(PASSWD_PATH, "r");
    if (fp == NULL) {
        return false;
    }

    size_t name_len = strlen(name);
    char *line = NULL;
    size_t cap = 0;
    bool found = false;

    while (getline(&line, &cap, fp) != -1) {
        if (strncmp(line, name, name_len) == 0 && line[name_len] == ':') {
            found = true;
            break;
        }
    }

    free(line);
    fclose(fp);
    return found;
}

static int append_passwd_entry(pam_handle_t *pamh, const struct passwd *pw, const char *new_name) {
    if (lckpwdf() != 0) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: lckpwdf() failed: %s", strerror(errno));
        return -1;
    }

    int rc = -1;

    if (passwd_user_exists(new_name)) {
        rc = 0;
        goto unlock;
    }

    FILE *fp = fopen(PASSWD_PATH, "a");
    if (fp == NULL) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: failed to open %s: %s", PASSWD_PATH, strerror(errno));
        goto unlock;
    }

    const char *gecos = (pw->pw_gecos != NULL) ? pw->pw_gecos : "";
    const char *dir = (pw->pw_dir != NULL) ? pw->pw_dir : "/nonexistent";
    const char *shell = (pw->pw_shell != NULL) ? pw->pw_shell : "/usr/sbin/nologin";

    /* Reject colons/newlines in fields to prevent /etc/passwd injection */
    if (strpbrk(new_name, ":\n\r") != NULL ||
        strpbrk(gecos, ":\n\r") != NULL ||
        strpbrk(dir, ":\n\r") != NULL ||
        strpbrk(shell, ":\n\r") != NULL) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: invalid characters in passwd fields for %s", new_name);
        fclose(fp);
        goto unlock;
    }

    int written = fprintf(fp, "%s:x:%u:%u:%s:%s:%s\n",
                          new_name,
                          (unsigned int)pw->pw_uid,
                          (unsigned int)pw->pw_gid,
                          gecos,
                          dir,
                          shell);
    if (written < 0) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: write to %s failed: %s", PASSWD_PATH, strerror(errno));
        fclose(fp);
        goto unlock;
    }

    if (fflush(fp) != 0 || fsync(fileno(fp)) != 0) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: flush/fsync on %s failed: %s", PASSWD_PATH, strerror(errno));
        fclose(fp);
        goto unlock;
    }

    if (fclose(fp) != 0) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: fclose on %s failed: %s", PASSWD_PATH, strerror(errno));
        goto unlock;
    }

    rc = 0;

unlock:
    if (ulckpwdf() != 0) {
        pam_syslog(pamh, LOG_WARNING, "pam_numericfix: ulckpwdf() failed: %s", strerror(errno));
    }
    return rc;
}

PAM_EXTERN int pam_sm_open_session(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    (void)flags;
    (void)argc;
    (void)argv;

    const char *username = NULL;
    int pam_err = pam_get_user(pamh, &username, NULL);
    if (pam_err != PAM_SUCCESS || username == NULL || *username == '\0') {
        pam_syslog(pamh, LOG_WARNING, "pam_numericfix: could not retrieve PAM_USER");
        return PAM_IGNORE;
    }

    if (!is_all_digits(username)) {
        return PAM_IGNORE;
    }

    errno = 0;
    struct passwd *pw = getpwnam(username);
    if (pw == NULL) {
        if (errno != 0) {
            pam_syslog(pamh, LOG_ERR, "pam_numericfix: getpwnam(%s) error: %s", username, strerror(errno));
        } else {
            pam_syslog(pamh, LOG_INFO, "pam_numericfix: user %s not found; ignoring", username);
        }
        return PAM_IGNORE;
    }

    char new_name[LOGIN_NAME_MAX > 0 ? LOGIN_NAME_MAX : 256];
    int needed = snprintf(new_name, sizeof(new_name), "%s%s", PREFIX, username);
    if (needed < 0 || (size_t)needed >= sizeof(new_name)) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: prefixed username too long for %s", username);
        return PAM_SYSTEM_ERR;
    }

    if (append_passwd_entry(pamh, pw, new_name) != 0) {
        return PAM_SYSTEM_ERR;
    }

    pam_err = pam_set_item(pamh, PAM_USER, new_name);
    if (pam_err != PAM_SUCCESS) {
        pam_syslog(pamh, LOG_ERR, "pam_numericfix: pam_set_item(PAM_USER, %s) failed: %s",
                   new_name, pam_strerror(pamh, pam_err));
        return PAM_SYSTEM_ERR;
    }

    pam_syslog(pamh, LOG_INFO, "pam_numericfix: mapped PAM_USER %s -> %s (uid=%u)",
               username, new_name, (unsigned int)pw->pw_uid);
    return PAM_SUCCESS;
}

PAM_EXTERN int pam_sm_close_session(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    (void)pamh;
    (void)flags;
    (void)argc;
    (void)argv;
    return PAM_SUCCESS;
}
