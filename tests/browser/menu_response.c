/* Compile the same parser, menu, command queue and outgoing packet check
 * under the page's actual host switches and WebAssembly layout. */
#define main runMenus
#include "../lp64/ui/menufiles.c"
#undef main

int main(void)
{
    char *args[] = {"menus", "response", NULL};
    return runMenus(2, args);
}

int ___tolower(int c) { return tolower(c); }
int ___toupper(int c) { return toupper(c); }
