int arabic_has(const char *text);
int arabic_rtl(const char *text);
int arabic_text(Drw *drw, int x, int y, unsigned int w, unsigned int h, unsigned int lpad, const char *text, int invert);
int arabic_cursor(Drw *drw, const char *text, size_t at, unsigned int w);
char *arabic_fold(const char *text);
void arabic_setup(const char *const *names, size_t count, double scale, double thicken);
void arabic_free(void);
