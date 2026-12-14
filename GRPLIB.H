/*
 * GRPLIB.H
 *
 * Based on public-domain source code.
 * Modified for GRPLIB AT by Masami.H in 2000 and 2002.
 * Current author identification (2026): Masami.H.M
 *
 * SPDX-License-Identifier: 0BSD
 *
 * BSD Zero Clause License
 *
 * Permission to use, copy, modify, and/or distribute this software
 * for any purpose with or without fee is hereby granted.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL
 * WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE
 * AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL
 * DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA
 * OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER
 * TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
 * PERFORMANCE OF THIS SOFTWARE.
 */

#ifndef __GRPLIB_H
#define __GRPLIB_H

#ifndef	PI
#define	PI					3.1415926535897932386
#endif

#define	SWAP( x, y )		{ int t; t = ( x ); ( x ) = ( y ); ( y ) = t; }
#define	deg2rad( i )		( (double) i * PI / 180 )
#define	rad45				0.707106781186547573
												/* 1 / sqrt( 2 )		*/


struct polytops
{
	int		x[4];
	int		y[4];
};


struct arccoords
{
	int		cx, cy;								/* 中心座標				*/
	int		sx, sy;								/* 開始座標				*/
	int		ex, ey;								/* 終了座標				*/
};


/*-//----------------------------------------------------------------------*/
/*
;-//-- VESA 情報
*/
struct VgaInfoBlockType
{
	char				VESASignature[4];
	unsigned int		VESAVersion;
	char far*			OEMStringPtr;
	unsigned char		Capabilities[4];
	unsigned int far*	VideoModePtr;
	char				dummy[0xEE];			/* Pad to 256			*/
};


/*
;-//-- VESA のモード依存情報
*/
struct ModeInfoBlockType
{
	unsigned int	ModeAttributes;
	unsigned char	WinAAttributes;
	unsigned char	WinBAttributes;
	unsigned int	WinGranularity;
	unsigned int	WinSize;					/* WindowSize			*/
	unsigned int	WinASegment;				/* WindowSegmentA		*/
	unsigned int	WinBSegment;				/* WindowSegmentB		*/
	unsigned int	(far* WinFuncPtr)();		/* WindowMove  - call	*/
	unsigned int	BytesPerScanLine;			/* Bytes / Line			*/

	unsigned int	XResolution;
	unsigned int	YResolution;
	unsigned char	XCharSize;
	unsigned char	YCharSize;
	unsigned char	NumberOfPlanes;
	unsigned char	BitsPerPixel;
	unsigned char	NumberOfBanks;
	unsigned char	MemoryModel;
	unsigned char	BankSize;

	char			dummy[0xE3];				/* Pad to 256			*/
};


/*-//----------------------------------------------------------------------*/
int roundoff( double x );

void modechange( int mode );
void setvramwindow( int unit );

int get_videomode();
int set_videomode( int mode );
int get_viewplane();
int set_viewplane( int plane );
int get_rwplane();
int set_rwplane( int plane );
void wait_vsync();
void set_pal( int pal, int r, int g, int b );
void set_pals( char far* paltbl, int start, int len );

char far* point( int x, int y );
void pset( unsigned int x, unsigned int y, int c );
void line( int x1, int y1, int x2, int y2, int c );

void hline( int x1, int x2, int y, int c );
void vline( int x, int y1, int y2, int c );

void circle( int cx, int cy, int r, int c );
void circlethick( int cx, int cy, int ri, int ro, int c );
void circlefill( int cx, int cy, int r, int c );
void arc( int cx, int cy, double start, double end, int r, int c );
void arcthick( int cx, int cy, double start, double end, int ri, int re, int c );
void arcfill( int cx, int cy, double start, double end, int r, int c );

void rectangle( int x1, int y1, int x2, int y2, int c );
void rectanglefill( int x1, int y1, int x2, int y2, int c );
void box( struct polytops* tops, int c );
void boxfill( struct polytops* tops, int c );

void vramclear();

void get_font( unsigned int sjis, char* buf );
void set_font( unsigned int sjis, char* buf );
void put_font( int x, int y, unsigned int sjis, int bgcol, int col );
void put_string( int x, int y, unsigned char* s, int bgcol, int col );


#endif
