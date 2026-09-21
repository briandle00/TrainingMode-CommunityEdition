// Melee Lab edition, the practice loop: event options by their menu names
// (F2). Pure functions over EventMenu / EventOption, included by practice.c
// and by tests/practice_menu_test.c, which runs them on the host.

static int Practice_LowerCh(int c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

// the same words, case aside
static int Practice_NameEq(const char *a, const char *b)
{
    if (a == NULL)
        return 0;
    while (*a && Practice_LowerCh(*a) == Practice_LowerCh(*b)) { a++; b++; }
    return *a == 0 && *b == 0;
}

// the next menu name in a path ('>' or '/' between them), spaces trimmed
static const char *Practice_PathPart(const char *p, char *out, int size)
{
    while (*p == ' ')
        p++;
    int n = 0;
    while (*p && *p != '>' && *p != '/') {
        if (n < size - 1)
            out[n++] = *p;
        p++;
    }
    while (n > 0 && out[n - 1] == ' ')
        n--;
    out[n] = 0;
    return *p ? p + 1 : NULL;
}

// Does this option answer to this name: its own, or for a submenu the title
// of the menu it opens too ("OSDs" is the Lab's "OSD Menu")
static int Practice_OptionIs(EventOption *o, const char *name)
{
    if (Practice_NameEq(o->name, name))
        return 1;
    return o->kind == OPTKIND_MENU && o->menu != NULL && Practice_NameEq(o->menu->name, name);
}

// the whole path, starting in this menu
static EventOption *Practice_FindFrom(EventMenu *menu, const char *path)
{
    char part[64];
    const char *rest = Practice_PathPart(path, part, sizeof(part));
    while (menu != NULL) {
        EventOption *found = NULL;
        for (int i = 0; i < menu->option_num; i++) {
            EventOption *o = &menu->options[i];
            // the last part is the option itself, by its own name
            if (rest == NULL ? Practice_NameEq(o->name, part) : Practice_OptionIs(o, part)) {
                found = o;
                break;
            }
        }
        if (found == NULL)
            return NULL;
        if (rest == NULL)
            return found;
        if (found->kind != OPTKIND_MENU)
            return NULL;
        menu = found->menu;
        rest = Practice_PathPart(rest, part, sizeof(part));
    }
    return NULL;
}

// An option by its path: "General > OSD Menu > Fastfall Timing", or starting
// from any menu down ("OSDs > Fastfall Timing"), or a name alone. The event's
// top menu first, then every submenu, depth first; the first match wins.
static EventOption *Practice_FindOption(EventMenu *menu, const char *path, int depth)
{
    if (menu == NULL || depth > 6)
        return NULL;
    EventOption *o = Practice_FindFrom(menu, path);
    for (int i = 0; o == NULL && i < menu->option_num; i++) {
        if (menu->options[i].kind == OPTKIND_MENU)
            o = Practice_FindOption(menu->options[i].menu, path, depth + 1);
    }
    return o;
}

static int Practice_ParseInt(const char *s, int *out)
{
    int neg = 0, v = 0, digits = 0;
    while (*s == ' ')
        s++;
    if (*s == '-' || *s == '+')
        neg = *s++ == '-';
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s++ - '0');
        digits++;
    }
    while (*s == ' ' || *s == '%' || *s == 'f')
        s++;                      // "104%", "12f": as the menu prints them
    if (!digits || *s)
        return 0;
    *out = neg ? -v : v;
    return 1;
}

// A value as the menu shows it, for this option: one of a list's names, a
// number in range (a trailing "%" or "f" as the menu prints it is fine), or
// On / Off. PRACTICE_OPT_SET with *out, or why not.
static int Practice_OptionValue(EventOption *o, const char *value, int *out)
{
    int val = 0;
    switch (o->kind)
    {
    case OPTKIND_STRING: {
        int i;
        for (i = 0; i < o->value_num; i++) {
            if (Practice_NameEq(o->values[i], value))
                break;
        }
        if (i >= o->value_num)
            return PRACTICE_OPT_BAD_VALUE;
        val = i;
        break;
    }
    case OPTKIND_INT:
        if (!Practice_ParseInt(value, &val))
            return PRACTICE_OPT_BAD_VALUE;
        break;
    case OPTKIND_TOGGLE:
        if (Practice_NameEq("On", value) || Practice_NameEq("1", value))
            val = 1;
        else if (Practice_NameEq("Off", value) || Practice_NameEq("0", value))
            val = 0;
        else
            return PRACTICE_OPT_BAD_VALUE;
        break;
    default:
        return PRACTICE_OPT_NOT_VALUE;
    }
    if (o->kind != OPTKIND_TOGGLE && (val < o->value_min || val - o->value_min >= o->value_num))
        return PRACTICE_OPT_BAD_VALUE;
    *out = val;
    return PRACTICE_OPT_SET;
}
