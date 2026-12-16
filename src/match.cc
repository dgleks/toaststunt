/******************************************************************************
  Copyright (c) 1992, 1995, 1996 Xerox Corporation.  All rights reserved.
  Portions of this code were written by Stephen White, aka ghond.
  Use and copying of this software and preparation of derivative works based
  upon this software are permitted.  Any distribution of this software or
  derivative works must comply with all applicable United States export
  control laws.  This software is made available AS IS, and Xerox Corporation
  makes no warranty about the software, its performance or its conformity to
  any specification.  Any person obtaining a copy of this software is requested
  to send their name and post office or electronic mail address to:
    Pavel Curtis
    Xerox PARC
    3333 Coyote Hill Rd.
    Palo Alto, CA 94304
    Pavel@Xerox.Com
 *****************************************************************************/

#include <errno.h>
#include <limits.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "config.h"
#include "db.h"
#include "functions.h"
#include "list.h"
#include "match.h"
#include "server.h"
#include "structures.h"
#include "tasks.h"
#include "utils.h"

enum match_type {
    MATCH_NONE,
    MATCH_FULL,
    MATCH_PART,
};

struct match_contents_data {
    Var keys;
    Var contents;
};

static const std::unordered_map<std::string, int> base_ordinals = {
    {"first", 1},
    {"second", 2},
    {"third", 3},
    {"fourth", 4},
    {"fifth", 5},
    {"sixth", 6},
    {"seventh", 7},
    {"eighth", 8},
    {"ninth", 9},
    {"tenth", 10},
    {"eleventh", 11},
    {"twelfth", 12},
    {"twelth", 12},
    {"thirteenth", 13},
    {"fourteenth", 14},
    {"fifteenth", 15},
    {"sixteenth", 16},
    {"seventeenth", 17},
    {"seventeeth", 17},
    {"eighteenth", 18},
    {"nineteenth", 19},
    {"twentieth", 20},
    {"thirtieth", 30},
    {"fortieth", 40},
    {"fourtieth", 40},
    {"fiftieth", 50},
    {"sixtieth", 60},
    {"seventieth", 70},
    {"eightieth", 80},
    {"ninetieth", 90}
};

static const std::unordered_map<std::string, int> tens_prefixes = {
    {"twenty", 20},
    {"thirty", 30},
    {"forty", 40},
    {"fourty", 40},
    {"fifty", 50},
    {"sixty", 60},
    {"seventy", 70},
    {"eighty", 80},
    {"ninety", 90},
    {"ninty", 90}
};

static int
append_content(void *data, Objid oid)
{
    Var *contents = (Var *)data;

    *contents = listappend(*contents, Var::new_obj(oid));
    return 0;
}

static std::string
lower_string(const char *text)
{
    std::string result = text ? text : "";

    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return tolower(c); });
    return result;
}

static int
compare_token_vars(const void *lhs, const void *rhs)
{
    const Var *left = (const Var *)lhs;
    const Var *right = (const Var *)rhs;

    return strcasecmp(left->v.str, right->v.str);
}

static Var
split_words(const char *text)
{
    Var result = new_list(0);
    const char *p = text;

    if (!text)
        return result;

    while (*p) {
        while (*p && isspace((unsigned char)*p))
            p++;

        if (!*p)
            break;

        const char *start = p;
        while (*p && !isspace((unsigned char)*p))
            p++;

        result = listappend(result, str_dup_to_var(std::string(start, p - start).c_str()));
    }

    return result;
}

static Var
join_words(Var words)
{
    std::string result;
    int count = listlength(words);

    for (int i = 1; i <= count; i++) {
        if (i > 1)
            result += ' ';
        result += words.v.list[i].v.str;
    }

    return str_dup_to_var(result.c_str());
}

static Var
sanitize_string_list(Var raw)
{
    Var result = new_list(0);

    if (raw.type == TYPE_STR) {
        if (raw.v.str && raw.v.str[0] != '\0')
            result = listappend(result, var_ref(raw));
    } else if (raw.type == TYPE_LIST) {
        Var value;
        int i, count;

        FOR_EACH(value, raw, i, count) {
            if (value.type == TYPE_STR && value.v.str && value.v.str[0] != '\0')
                result = listappend(result, var_ref(value));
        }
    }

    free_var(raw);
    return result;
}

static Var
sanitize_object_list(Var raw)
{
    Var result = new_list(0);

    if (raw.type == TYPE_LIST) {
        Var value;
        int i, count;

        FOR_EACH(value, raw, i, count) {
            if (value.type == TYPE_OBJ && valid(value.v.obj))
                result = listappend(result, var_ref(value));
        }
    }

    free_var(raw);
    return result;
}

static Var
default_aliases(Objid oid)
{
    Var aliases = new_list(0);
    db_prop_handle h = db_find_property(Var::new_obj(oid), "aliases", nullptr);

    if (h.ptr) {
        Var value = db_property_value(h);

        if (!db_is_property_built_in(h))
            value = var_ref(value);

        aliases = sanitize_string_list(value);
    }

    aliases = listinsert(aliases, str_dup_to_var(db_object_name(oid)), 1);
    return aliases;
}

static Var
get_aliases(Objid oid, Objid player)
{
    if (valid(player) && server_int_option_cached(SVO_MATCH_MODE) > 0) {
        Var aliases = new_list(0);

        if (run_server_task(player, Var::new_obj(oid), "aliases", new_list(0), "", &aliases) == OUTCOME_DONE
                && aliases.type == TYPE_LIST) {
            return sanitize_string_list(aliases);
        }

        free_var(aliases);
    }

    return default_aliases(oid);
}

static Var
default_contents(Objid oid)
{
    Var contents = new_list(0);

    if (valid(oid))
        db_for_all_contents(oid, append_content, &contents);

    return contents;
}

static Var
get_contents(Objid oid, Objid player)
{
    if (valid(player) && server_int_option_cached(SVO_MATCH_MODE) > 0) {
        Var contents = new_list(0);

        if (run_server_task(player, Var::new_obj(oid), "contents", new_list(0), "", &contents) == OUTCOME_DONE
                && contents.type == TYPE_LIST) {
            return sanitize_object_list(contents);
        }

        free_var(contents);
    }

    return default_contents(oid);
}

static Var
compile_keys_for_player(Var *targets, Objid player)
{
    Var &target_list = *targets;
    Var keys = new_list(0);
    Var target;
    int i, count;

    FOR_EACH(target, target_list, i, count) {
        Var target_keys = new_list(0);

        switch (target.type) {
            case TYPE_STR:
                target_keys = listappend(target_keys, str_dup_to_var(target.v.str));
                break;
            case TYPE_OBJ:
                if (!is_valid(target)) {
                    free_var(target_keys);
                    free_var(keys);
                    return new_list(0);
                }

                free_var(target_keys);
                target_keys = get_aliases(target.v.obj, player);
                break;
            case TYPE_LIST: {
                Var alias;
                int j, alias_count;

                FOR_EACH(alias, target, j, alias_count) {
                    if (alias.type != TYPE_STR) {
                        free_var(target_keys);
                        free_var(keys);
                        return new_list(0);
                    }

                    if (alias.v.str && alias.v.str[0] != '\0')
                        target_keys = listappend(target_keys, var_ref(alias));
                }
                break;
            }
            default:
                free_var(target_keys);
                free_var(keys);
                return new_list(0);
        }

        keys = listappend(keys, target_keys);
    }

    return keys;
}

static std::pair<int, std::string>
parse_ordinal_token(const char *word)
{
    if (!word || !word[0])
        return std::make_pair(0, std::string());

    const char *p = word;
    while (*p && isdigit((unsigned char)*p))
        p++;

    /* Numbers too big to be an ordinal are treated as plain text. */
    long number = 0;
    if (p != word) {
        errno = 0;
        number = strtol(word, nullptr, 10);
        if (errno == ERANGE || number > INT_MAX)
            return std::make_pair(0, std::string(word));
    }

    if (p != word && *p == '.')
        return std::make_pair((int) number, std::string(p + 1));

    if (p != word
            && (!strcasecmp(p, "st")
                || !strcasecmp(p, "nd")
                || !strcasecmp(p, "rd")
                || !strcasecmp(p, "th")))
        return std::make_pair((int) number, std::string());

    std::string lowered = lower_string(word);
    auto found = base_ordinals.find(lowered);
    if (found != base_ordinals.end())
        return std::make_pair(found->second, std::string());

    std::string::size_type hyphen = lowered.find('-');
    if (hyphen != std::string::npos) {
        std::string prefix = lowered.substr(0, hyphen);
        std::string suffix = lowered.substr(hyphen + 1);

        auto tens = tens_prefixes.find(prefix);
        auto ones = base_ordinals.find(suffix);
        if (tens != tens_prefixes.end()
                && ones != base_ordinals.end()
                && ones->second > 0
                && ones->second < 10) {
            return std::make_pair(tens->second + ones->second, std::string());
        }
    }

    return std::make_pair(0, std::string(word));
}

static package
bf_parse_ordinal(Var arglist, Byte next, void *vdata, Objid progr)
{
    Var tokens = split_words(arglist.v.list[1].v.str);
    Var result = new_list(2);
    int ordinal = 0;

    if (listlength(tokens) >= 1) {
        std::pair<int, std::string> parsed = parse_ordinal_token(tokens.v.list[1].v.str);

        ordinal = parsed.first;
        if (ordinal > 0) {
            if (parsed.second.empty()) {
                tokens = listdelete(tokens, 1);
            } else {
                free_var(tokens.v.list[1]);
                tokens.v.list[1] = str_dup_to_var(parsed.second.c_str());
            }
        }
    }

    result.v.list[1] = Var::new_int(ordinal);
    result.v.list[2] = join_words(tokens);

    free_var(tokens);
    free_var(arglist);
    return make_var_pack(result);
}

static Var
prepare_tokens(Var input)
{
    Var tokens = new_list(0);

    if (input.type == TYPE_STR) {
        tokens = split_words(input.v.str);
    } else if (input.type == TYPE_LIST) {
        Var value;
        int i, count;

        FOR_EACH(value, input, i, count) {
            if (value.type == TYPE_STR && value.v.str && value.v.str[0] != '\0')
                tokens = listconcat(tokens, split_words(value.v.str));
        }
    } else {
        free_var(input);
        return tokens;
    }

    free_var(input);

    if (listlength(tokens) > 1)
        qsort(&(tokens.v.list[1]), listlength(tokens), sizeof(Var), compare_token_vars);

    return tokens;
}

static enum match_type
match_tokens(Var tokens, Var aliases)
{
    std::vector<bool> used(listlength(aliases) + 1, false);
    enum match_type match = MATCH_NONE;
    int i, token_count;
    Var token;

    FOR_EACH(token, tokens, i, token_count) {
        enum match_type best = MATCH_NONE;
        int best_index = 0;
        size_t token_len = strlen(token.v.str);
        Var alias;
        int j, alias_count;

        FOR_EACH(alias, aliases, j, alias_count) {
            size_t alias_len;
            enum match_type candidate;

            if (used[j])
                continue;

            alias_len = strlen(alias.v.str);
            if (token_len > alias_len)
                continue;

            if (strncasecmp(alias.v.str, token.v.str, token_len))
                continue;

            candidate = token_len == alias_len ? MATCH_FULL : MATCH_PART;
            if (candidate > best) {
                best = candidate;
                best_index = j;
                if (candidate == MATCH_FULL)
                    break;
            }
        }

        if (best == MATCH_NONE)
            return MATCH_NONE;

        used[best_index] = true;
        match = (enum match_type) std::max((int) match, (int) best);
    }

    return match;
}

static enum match_type
match_target(Var tokens, Var target)
{
    enum match_type best = MATCH_NONE;

    if (target.type == TYPE_STR) {
        Var alias_tokens = prepare_tokens(var_ref(target));

        if (listlength(alias_tokens) > 0)
            best = match_tokens(tokens, alias_tokens);

        free_var(alias_tokens);
    } else if (target.type == TYPE_LIST) {
        Var alias;
        int i, count;

        FOR_EACH(alias, target, i, count) {
            if (alias.type != TYPE_STR || !alias.v.str || alias.v.str[0] == '\0')
                continue;

            Var alias_tokens = prepare_tokens(var_ref(alias));
            enum match_type match = MATCH_NONE;

            if (listlength(alias_tokens) > 0)
                match = match_tokens(tokens, alias_tokens);

            free_var(alias_tokens);

            if (match == MATCH_FULL)
                return MATCH_FULL;
            if (match == MATCH_PART)
                best = MATCH_PART;
        }
    }

    return best;
}

static match_contents_data
contents_for_match(Objid player)
{
    match_contents_data result = {new_list(0), new_list(0)};

    if (valid(player) && server_int_option_cached(SVO_MATCH_MODE) >= 2) {
        Var raw = new_list(0);

        if (run_server_task(player, Var::new_obj(player), "contents_for_match", new_list(0), "", &raw) == OUTCOME_DONE
                && raw.type == TYPE_LIST
                && listlength(raw) == 2
                && raw.v.list[1].type == TYPE_LIST
                && raw.v.list[2].type == TYPE_LIST
                && listlength(raw.v.list[1]) == listlength(raw.v.list[2])) {
            Var raw_keys = var_ref(raw.v.list[1]);
            Var raw_contents = var_ref(raw.v.list[2]);
            Var keys = listlength(raw_keys) == 0 ? new_list(0) : compile_keys_for_player(&raw_keys, player);
            Var contents = sanitize_object_list(raw_contents);
            bool valid_pair = listlength(keys) == listlength(raw_keys)
                              && listlength(keys) == listlength(contents);

            free_var(raw_keys);
            free_var(raw);

            if (valid_pair) {
                result.keys = keys;
                result.contents = contents;
                return result;
            }

            free_var(keys);
            free_var(contents);
        } else if (raw.type != TYPE_NONE) {
            free_var(raw);
        }
    }

    Objid location = db_object_location(player);
    int step;
    Objid oid;

    for (oid = player, step = 0; step < 2; oid = location, step++) {
        if (!valid(oid))
            continue;

        result.contents = listconcat(result.contents, get_contents(oid, player));
    }

    Var content;
    int i, count;
    FOR_EACH(content, result.contents, i, count)
        result.keys = listappend(result.keys, get_aliases(content.v.obj, player));

    return result;
}

Var
compile_keys(Var *targets)
{
    return compile_keys_for_player(targets, NOTHING);
}

void
init_match_cache(match_cache *cache, Objid player)
{
    cache->player = player;
    cache->loaded = false;
}

void
free_match_cache(match_cache *cache)
{
    if (cache->loaded) {
        free_var(cache->keys);
        free_var(cache->contents);
        cache->loaded = false;
    }
}

Objid
match_object(Objid player, const char *name)
{
    match_cache cache;

    init_match_cache(&cache, player);
    Objid result = match_object_cached(&cache, name);
    free_match_cache(&cache);

    return result;
}

Objid
match_object_cached(match_cache *cache, const char *name)
{
    Objid player = cache->player;

    if (name[0] == '\0')
        return NOTHING;
    if (!valid(player))
        return FAILED_MATCH;
    if (is_programmer(player) && name[0] == '#') {
        char *p;
        Objid r = strtol(name + 1, &p, 10);

        if (*p != '\0' || !valid(r))
            return FAILED_MATCH;
        return r;
    }
    if (is_programmer(player) && name[0] == '$') {
        Objid r = get_system_object(name + 1);

        if (!valid(r))
            return FAILED_MATCH;
        return r;
    }
    if (!strcasecmp(name, "me"))
        return player;
    if (!strcasecmp(name, "here"))
        return db_object_location(player);

    if (!cache->loaded) {
        match_contents_data data = contents_for_match(player);

        cache->keys = data.keys;
        cache->contents = data.contents;
        cache->loaded = true;
    }

    std::vector<int> matches = complex_match(name, &cache->keys);

    if (matches.empty())
        return FAILED_MATCH;
    if (matches.size() == 1)
        return cache->contents.v.list[matches[0]].v.obj;
    return AMBIGUOUS;
}

std::vector<int>
complex_match(const char *subject, Var *targets)
{
    std::vector<int> full_matches;
    std::vector<int> part_matches;

    if (!subject || subject[0] == '\0' || !targets || targets->type != TYPE_LIST || listlength(*targets) <= 0)
        return full_matches;

    Var tokens = split_words(subject);
    int ordinal = 0;

    if (listlength(tokens) >= 1) {
        std::pair<int, std::string> parsed = parse_ordinal_token(tokens.v.list[1].v.str);

        if (parsed.first > 0) {
            ordinal = parsed.first;
            if (parsed.second.empty()) {
                tokens = listdelete(tokens, 1);
            } else {
                free_var(tokens.v.list[1]);
                tokens.v.list[1] = str_dup_to_var(parsed.second.c_str());
            }
        }
    }

    tokens = prepare_tokens(tokens);

    if (listlength(tokens) <= 0) {
        free_var(tokens);
        return full_matches;
    }

    Var &target_list = *targets;
    Var target;
    int i, count;
    FOR_EACH(target, target_list, i, count) {
        switch (match_target(tokens, target)) {
            case MATCH_FULL:
                full_matches.push_back(i);
                break;
            case MATCH_PART:
                part_matches.push_back(i);
                break;
            case MATCH_NONE:
                break;
        }
    }

    free_var(tokens);

    if (ordinal > 0) {
        std::vector<int> ordinal_match;

        if ((size_t) ordinal <= full_matches.size())
            ordinal_match.push_back(full_matches[ordinal - 1]);
        else if ((size_t) ordinal <= part_matches.size())
            ordinal_match.push_back(part_matches[ordinal - 1]);

        return ordinal_match;
    }

    return full_matches.empty() ? part_matches : full_matches;
}

void
register_match(void)
{
    register_function("parse_ordinal", 1, 1, bf_parse_ordinal, TYPE_STR);
}
