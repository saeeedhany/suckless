typedef struct {
	int valid;
	int asked;
	Rune before, after;
	int rtl;
	int cap;
	Glyph *vis;
	int *tovis;
	int *tolog;
} Bidi;

int isarabic(Rune);
int ishidden(Rune);
int lettersof(Rune, Rune *);
void bidilayout(Bidi *, const Glyph *, int, int, int, Rune, Rune);
void bidiplain(Bidi *, const Glyph *, int);
void bidifree(Bidi *);
