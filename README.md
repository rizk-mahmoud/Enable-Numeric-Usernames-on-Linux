# Enable-Numeric-Usernames-on-Linux
Instructions to enable numeric usernames on Linux systems.

## Context
It is not allowed to have only digits username, according to https://systemd.io/USER_NAMES :
- Debian/Ubuntu based systems enforce the regular expression ^[a-z][-a-z0-9]*$, i.e. only lower case ASCII letters, digits and hyphens. As first character only lowercase ASCII letters are allowed. This regular expression is configurable by the administrator at runtime though. This rule enforces a minimum length of one character but no maximum length.
- No names consisting fully of digits (rationale: avoid confusion with numeric UID/GID specifications)
- Similar, no names consisting of an initial hyphen and otherwise entirely made up of digits (rationale: avoid confusion with negative, numeric UID/GID specifications, e.g. -1)

## About PAM
- 

## Idea
Add a middleman to intervene between the request sent to systemd and the launching of the session. This will take the numeric username, add a string prefix to it, copy its informations, and finally create a pseudo account in the /etc/passwd. When a session is launching it will first look into /etc/passwd for $prefix_numeric_username and get the right information of the $numeric_username.

## Procedure:
- Install and configure lightdm if currently you are using gdm
- download and compile pam_numericfix.c or download and install the pam_numericfix.so  
- go to /etc/pam.d/ - edit systemd-user and common-session:
  insert a new line just before pam_systemd.so, like this:
  
  - session   optional    pam_numericfix.so
  - session   optional    pam_systemd.so
 
