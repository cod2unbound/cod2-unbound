#ifndef COD2X_NEWS147_H
#define COD2X_NEWS147_H
enum { COD2X_NEWS_LIMIT = 16 };
typedef struct {
    char title[256], body[4096], url[256], image[512], start[48], end[48];
} Cod2xCard;
typedef struct {
    unsigned generation;
    int posts, events;
    Cod2xCard event[COD2X_NEWS_LIMIT], post[COD2X_NEWS_LIMIT];
    char changes[65536], versions[114688];
} Cod2xNews;
const Cod2xNews *Cod2x_MenuNews(int panel);
#endif
