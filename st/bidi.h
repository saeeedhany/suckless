typedef struct {
	int valid;
	int asked;
	int rtl;
	int cap;
	Glyph *vis;
	int *tovis;
	int *tolog;
} Bidi;

int isarabic(Rune);
int ishidden(Rune);
int lettersof(Rune, Rune *);
void bidilayout(Bidi *, const Glyph *, int, int, int);
void bidiplain(Bidi *, const Glyph *, int);
void bidifree(Bidi *);
