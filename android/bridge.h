#pragma once
#include "core.h"
void list_accounts(Job *j);
bool mobile_credential(const char *login, char *out, size_t cap);
void mobile_fetch(Job *j, const char *url, const char *key);
void mobile_copy(const char *text);
void mobile_remove(const char *login);
void mobile_form(J *fields);
J *mobile_poll(void);
