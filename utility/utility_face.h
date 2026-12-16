// Made by tools/gen_utility.py: never edit by hand. The places for text on utility's page, by id, and
// each one's alignment (op1f_text_set's), and where the page's columns stand.
#pragma once
enum { F_PN, F_WN, F_WV, F_BM, F_BMD, F_FQ, F_FQD, F_HZ, F_HZD, F_GN, F_PNO, F_WNO, F_WVO, F_BMO, F_BMDO, F_FQO, F_FQDO, F_HZO, F_HZDO, F_GNO, F_FXA, F_FXB, F_COUNT };
enum { PAGE_TEXTS = 10 };   // the page's own texts, then each one's darkened twin, then the notice's
static const char F_ID[F_COUNT][6] = {"pn", "wn", "wv", "bm", "bmd", "fq", "fqd", "hz", "hzd", "gn", "pno", "wno", "wvo", "bmo", "bmdo", "fqo", "fqdo", "hzo", "hzdo", "gno", "fxa", "fxb"};
static const unsigned char F_ALIGN[F_COUNT] = {1, 2, 2, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 0, 0, 0, 0, 0, 0, 1, 0, 0};
// each text's anchor: x, and its top
static const short F_X[F_COUNT] = {44, 468, 468, 12, 12, 12, 12, 12, 12, 446, 44, 468, 468, 12, 12, 12, 12, 12, 12, 446, 235, 270};
static const short F_Y[F_COUNT] = {8, 8, 29, 123, 123, 145, 145, 171, 171, 123, 8, 8, 29, 123, 123, 145, 145, 171, 171, 123, 102, 102};
// the FX OFF notice's frame: x, y, width, height, corner (the page is darkened round it)
enum { NOTICE_X = 107, NOTICE_Y = 75, NOTICE_W = 266, NOTICE_H = 72, NOTICE_R = 8 };
