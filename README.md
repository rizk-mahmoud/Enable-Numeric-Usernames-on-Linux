# Enable-Numeric-Usernames-on-Linux
Instructions to enable numeric usernames on Linux system, tested on `Ubuntu 26.04.1 LTS`.
### [Troubleshooting](https://github.com/rizk-mahmoud/Enable-Numeric-Usernames-on-Linux#troubleshoot) at the bottom
## Context
It is not allowed to have only digits username, according to [systemd user_names](https://systemd.io/USER_NAMES) :
- Debian/Ubuntu based systems enforce the regular expression ^[a-z][-a-z0-9]*$, i.e. only lower case ASCII letters, digits and hyphens. As first character only lowercase ASCII letters are allowed. This regular expression is configurable by the administrator at runtime though. This rule enforces a minimum length of one character but no maximum length.
- No names consisting fully of digits (rationale: avoid confusion with numeric UID/GID specifications)
- Similar, no names consisting of an initial hyphen and otherwise entirely made up of digits (rationale: avoid confusion with negative, numeric UID/GID specifications, e.g. -1)

## About PAM
According to [red hat](https://docs.redhat.com/en/documentation/red_hat_enterprise_linux/7/html/system-level_authentication_guide/pam_configuration_files) :
A PAM interface is essentially the type of authentication action which that specific module can perform. Four types of PAM module interface are available, each corresponding to a different aspect of the authentication and authorization process:
- auth — This module interface authenticates users. For example, it requests and verifies the validity of a password. Modules with this interface can also set credentials, such as group memberships.
- account — This module interface verifies that access is allowed. For example, it checks if a user account has expired or if a user is allowed to log in at a particular time of day.
- password — This module interface is used for changing user passwords.
- session — This module interface configures and manages user sessions. Modules with this interface can also perform additional tasks that are needed to allow access, like mounting a user's home directory and making the user's mailbox available.

## Idea
Add a middleman to intervene between the session launching and systemd verification. This will take the numeric username, add a string prefix to it, copy its information (note1), and finally create a pseudo account in the /etc/passwd. When a session is launching it will first look into /etc/passwd (note2) for `$prefix_numeric_username` and get the right information of the `$numeric_username`.
- note1: make sure the numeric username information are accessible through ldap:
  - `ldapsearch -x "(uid=$numeric_username)"`
- note2: make sure "files" comes before "ldap" and "systemd" in /etc/nsswitch.conf, for example:
  - passwd:     files ldap systemd. Same for group and shadow.

## Procedure:
- !!! IMPORTANT: CREATE A BACKUP OF `/etc/pam.d` 
- Install and configure lightdm if currently you are using gdm
- download and compile `pam_numericfix.c` or download `pam_numericfix.so`, then install it:
  - installation: `sudo cp pam_numericfix.so` into `/lib/x86_64-linux-gnu/security/` (might differ based on the OS, but it should be in the same dir as the other `pam_????.so` files)
- go to `/etc/pam.d/` - edit `systemd-user` and `common-session`:
  insert a new line just before `pam_systemd.so`, like this:
  - session   optional    pam_numericfix.so
  - session   optional    pam_systemd.so
- Make sure numeric usernames are not skipped by `/etc/nslcd.conf`, add this line at the bottom:
  - `validnames /^[a-zA-Z0-9._@$][a-zA-Z0-9._@$ \~-]*[a-zA-Z0-9._@$~-]$/`
- `reboot` and try to login with the `$numeric_username`

<a id="troubleshoot"></a>
## Troubleshoot:
- Got stuck at bootup, try this:
  1. bootup into recovery mode
  2. restore the backed up `/etc/pam.d` files
  3. `reboot`
  
