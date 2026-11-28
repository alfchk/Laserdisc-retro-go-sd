/* luac_gw : compile un script Lua (Singe) en bytecode pour la console.
 * Construit avec les sources Lua du core (lua_Number = float) et un gcc 32 bits
 * (int, size_t et pointeurs sur 4 octets, petit-boutiste) : meme format que la console.
 * usage : luac_gw entree.singe sortie.luac nom_du_chunk
 * Le bytecode est "strippe" (sans numeros de ligne) pour tenir dans le tas de la console. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lua.h"
#include "lauxlib.h"
#include "lobject.h"
#include "lstate.h"
#include "lundump.h"

/* utilise par lvm.c (conversions nombre -> texte a l'execution, jamais a la compilation) */
void gw_num2str(char *s, double n) { sprintf(s, "%.7g", n); }

static int writer(lua_State *L, const void *p, size_t sz, void *ud)
{
    (void)L;
    return fwrite(p, 1, sz, (FILE *)ud) == sz ? 0 : 1;
}

int main(int argc, char **argv)
{
    if (argc < 4) { fprintf(stderr, "usage : luac_gw entree sortie nom   |   luac_gw -mem fichier.luac...\n"); return 2; }
    if (!strcmp(argv[1], "-mem")) {          /* memoire Lua apres chargement de chaque fichier */
        lua_State *L = luaL_newstate();
        int base = lua_gc(L, LUA_GCCOUNTB, 0) + 1024 * lua_gc(L, LUA_GCCOUNT, 0);
        for (int i = 2; i < argc; i++) {
            FILE *f = fopen(argv[i], "rb"); if (!f) continue;
            fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
            char *b = malloc(n); fread(b, 1, n, f); fclose(f);
            int before = lua_gc(L, LUA_GCCOUNTB, 0) + 1024 * lua_gc(L, LUA_GCCOUNT, 0);
            if (luaL_loadbuffer(L, b, n, argv[i])) { printf("%s : %s\n", argv[i], lua_tostring(L, -1)); lua_pop(L, 1); }
            free(b);
            int after = lua_gc(L, LUA_GCCOUNTB, 0) + 1024 * lua_gc(L, LUA_GCCOUNT, 0);
            printf("%7d %7ld  %s\n", (after - before) / 1024, n / 1024, argv[i]);
        }
        printf("total %d Ko\n", (lua_gc(L, LUA_GCCOUNTB, 0) + 1024 * lua_gc(L, LUA_GCCOUNT, 0) - base) / 1024);
        return 0;
    }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = malloc(n + 1);
    if (fread(buf, 1, n, f) != (size_t)n) { fclose(f); return 1; }
    fclose(f);
    lua_State *L = luaL_newstate();
    if (luaL_loadbuffer(L, buf, n, argv[3])) { fprintf(stderr, "%s\n", lua_tostring(L, -1)); return 1; }
    FILE *o = fopen(argv[2], "wb");
    if (!o) { perror(argv[2]); return 1; }
    const Proto *pr = clvalue(L->top - 1)->l.p;
    int st = luaU_dump(L, pr, writer, o, 1);
    fclose(o);
    lua_close(L);
    return st;
}
