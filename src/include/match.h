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

#ifndef EXT_MATCH_H
#define EXT_MATCH_H 1

#include <vector>

#include "config.h"
#include "structures.h"

extern Var compile_keys(Var *targets);
extern Objid match_object(Objid player, const char *name);

/* The objects a player's commands are matched against.  Gathering them can
 * run MOO verbs (see $server_options.match_mode), so a caller matching
 * several names for the same command shares one cache between them.
 * init_match_cache() gathers nothing; the first match that needs the
 * objects does, and free_match_cache() releases them. */
struct match_cache {
    Objid player;
    bool loaded;
    Var keys;
    Var contents;
};

extern void init_match_cache(match_cache *cache, Objid player);
extern Objid match_object_cached(match_cache *cache, const char *name);
extern void free_match_cache(match_cache *cache);
extern std::vector<int> complex_match(const char *subject, Var *targets);

#endif
