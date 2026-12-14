/* GRPLIB AT			Ver1.01		by Masami.H		Mar15/02			*/
/*-//-------------------------------------------------------------------*/
/* Ver1.01 Mar15/02														*/
/* ・set_viewplane を VESA1.x 対応に・・・したつもり					*/
/* ・vramclear の仕様変更．vramclear( void ) → vramclear( int )		*/
/* ・Ｘ軸に水平な辺を持つ図形を描くときにうまく行かない box_sub の蟲	*/
/*   修正.																*/
/*-//-------------------------------------------------------------------*/

/*
 * GRPLIBAT.C
 *
 * Based on public-domain source code.
 * Modified by Masami.H in 2000 and 2002.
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

#include	<stdio.h>
#include	<stdlib.h>
#include	<dos.h>
#include	<math.h>
#include	<jctype.h>
#include	"grplib.h"
#ifndef	LSI_C
#include	<alloc.h>
#endif

#define	_XResolution		VesaModeInfo.XResolution
#define	_YResolution		VesaModeInfo.YResolution

struct	VgaInfoBlockType	VesaVgaInfo; 
struct	ModeInfoBlockType	VesaModeInfo;
static	int					winunit = 0;
							/* ウィンドウを 64kB 移動させる為の移動量	*/
static	unsigned int		byteperline;		/* Bytes / Line			*/
static	char far*			vp;					/* VRAM を指す Pointer	*/
static	long				startadr = 0;		/* 表画面？裏画面？		*/
static	int					openingbank = -1;	/* 開いているバンク		*/


/*-//-- VESA VGA モードの切り替え --------------------------------------*/
void modechange( int mode )
{
	int				status;
	union REGS		reg;
	struct SREGS	sreg;

											/* VESA BIOS 存在チェック	*/
	segread( &sreg );
	reg.x.ax = 0x4f00;
	reg.x.di = (int) &VesaVgaInfo;
	sreg.es = sreg.ds;
	int86x( 0x10, &reg, &reg, &sreg );

	if( reg.x.ax != 0x004f )
	{
		fprintf( stderr, "VESA BIOS - Not found.\n" );
		exit( 1 );
	}

											/* VESA VGA モード情報取得	*/
	reg.x.di = (int) &VesaModeInfo;
	reg.x.cx = mode;
	reg.x.ax = 0x4f01;
	int86x( 0x10, &reg, &reg, &sreg );
	status = reg.x.ax;

	if( ( status & 0x01 ) != 0x01 )
	{											/* hardware available	*/
		fprintf( stderr, "VESA Mode [%04x] - Not available.\n", mode );
		exit( 1 );
	}

	if( VesaModeInfo.WinSize != 64 )
	{
		fprintf( stderr, "VESA Winsize [%d Kb] - .\n", VesaModeInfo.WinSize );
		exit( 1 );
	}

									/* VESA VGA モードの切り替え実行	*/
	reg.x.bx = mode;
	reg.x.ax = 0x4f02;
	int86x( 0x10, &reg, &reg, &sreg );

	winunit = ( 64 / VesaModeInfo.WinGranularity );
	byteperline = VesaModeInfo.BytesPerScanLine;
}


/*-//-- 64kB 単位の VRAM バンク切り替え --------------------------------*/
void setvramwindow( int unit )
{
#ifdef	LSI_C
	_asm_( "push	dx" );
	_asm_( "mov		dx, ax", unit * winunit );
	_asm_( "xor		bx, bx" );					/* Window A				*/
	_asm_( "              ", 0x4f05 );			/* mov ax, 4f05 (^^;	*/
	( *VesaModeInfo.WinFuncPtr )();
	_asm_( "pop		dx" );
#else
	_DX = unit * winunit;
	_BX = 0;									/* Window A				*/
	_AX = 0x4f05;
	( *VesaModeInfo.WinFuncPtr )();
#endif
}


/*-//-- 表示モード設定 -------------------------------------------------*/
int get_videomode()
{
static
	int far* video_mode = (int far*) 0x00400049;

	return( *video_mode );
}


int set_videomode( int mode )
{
	union REGS	reg;

	mode &= 0x7f;
	reg.x.ax = mode;
	int86( 0x10, &reg, &reg );

	return( reg.x.ax );
}


/*-//-- 表示プレーン設定 -----------------------------------------------*/
int set_viewplane( int plane )
{
	union REGS	reg;

	reg.x.ax = 0x4f07;
/*	reg.x.bx = 0x0080;
*/	reg.x.bx = 0x0000;
	reg.x.cx = 0;
	reg.x.dx = plane ? _YResolution : 0;

	while(  ( inp( 0x03da ) & 0x08 ) );			/* VSYNC 終了まで待ち	*/
	int86( 0x10, &reg, &reg );
	while( !( inp( 0x03da ) & 0x08 ) );			/* VSYNC 発生まで待ち	*/

	return( reg.x.ax );
}


/*-//-- 書き込みプレーン設定 -------------------------------------------*/
int set_rwplane( int plane )
{
	if( !plane )
		startadr = 0;
	else
		startadr = (long)byteperline * _YResolution;

	return( plane );
}


/*-//-- VSYNC 待ち -----------------------------------------------------*/
void wait_vsync()
{
	while( !( inp( 0x03da ) & 0x08 ) );			/* VSYNC 発生まで待ち	*/
	while(  ( inp( 0x03da ) & 0x08 ) );			/* VSYNC 終了まで待ち	*/
}


/*-//-- バイトピクセル ( x, y ) を指す far ポインタを返す --------------*/
char far* point( int x, int y )
{
static
	int				openingbank = -1;	/* 最後に開いたバンクを記憶する	*/
	unsigned long	adr;				/* リニアな VRAM ポジション		*/
	unsigned int	bank;				/* adr / 64kB					*/

	adr = ( y * (long)byteperline + x ) + startadr;
										/* リニアポインタ値				*/
	bank = adr >> 16;					/* 64kBで割った値				*/

	/* バイトピクセル ( x, y ) の存在するバンクを 64kB 分開く */
	if( bank != openingbank )
	{
		setvramwindow( bank );
		openingbank = bank;
	}

	/* バイトピクセル ( x, y ) を指すポインタを生成する	*/
	return MK_FP( VesaModeInfo.WinASegment, (int) adr );
}


/*-//-- パレットの設定 -------------------------------------------------*/
void set_pal( int pal, int r, int g, int b )
{
	union REGS	reg;

	reg.x.bx = pal;
	reg.h.dh = r;
	reg.h.ch = g;
	reg.h.cl = b;
	reg.x.ax = 0x1010;

	int86( 0x10, &reg, &reg );
}

/* char paltbl[]= (r,g,b) (r,g,b) ...									*/
/* 開始パレット番号 = start, パレット数 = len							*/
void set_pals( char far* paltbl, int start, int len )
{
	union	REGS	reg;
	struct	SREGS	sreg;

	reg.x.ax = 0x1012;
	reg.x.bx = start;
	reg.x.cx = len;
	reg.x.dx = FP_OFF( paltbl );
	sreg.es = FP_SEG( paltbl );

	int86x( 0x10, &reg, &reg, &sreg );
}


/*-//-- フォントパターンの取得 -----------------------------------------*/
static void ( far* getfont_harf )() = NULL;
static void ( far* getfont_full )() = NULL;

static void set_getfontentry()
{
#ifdef	LSI_C
	union REGS		reg;
	struct SREGS	sreg;

	reg.x.ax = 0x5000;
	reg.x.bx = 0x0000;
	reg.x.dx = 0x0810;
	reg.x.bp = 0x0000;
	int86x( 0x15, &reg, &reg, &sreg );
	getfont_harf = MK_FP( sreg.es, reg.x.bx );

	reg.x.ax = 0x5000;
	reg.x.bx = 0x0100;
	reg.x.dx = 0x1010;
	reg.x.bp = 0x0000;
	int86x( 0x15, &reg, &reg, &sreg );
	getfont_full = MK_FP( sreg.es, reg.x.bx );

#else
	__emit__( 0x55 );							/* push	bp				*/
	_AX = 0x5000;
	_BX = 0x0000;
	_DX = 0x0810;
	_BP = 0x0000;
	__emit__( 0xcd, 0x15 );						/* int	15h				*/
	getfont_harf = MK_FP( _ES, _BX );			/* bp を戻す必要はない	*/

	_AX = 0x5000;
	_BX = 0x0100;
	_DX = 0x1010;
	_BP = 0x0000;
	__emit__( 0xcd, 0x15 );						/* int	15h				*/
	__emit__( 0x5d );							/* pop	bp				*/
	getfont_full = MK_FP( _ES, _BX );
#endif
}


void get_font( unsigned int sjis, char* buf )
{
	if( getfont_harf == NULL )
		set_getfontentry();

#ifdef	LSI_C
	_asm_( "push	si" );
	/* cx 保存はコンパイラが勝手に吐く									*/
	_asm_( "mov		si, ax", FP_OFF( buf ) );
	_asm_( "mov		es, ax", FP_SEG( buf ) );
	_asm_( "mov		cx, ax", sjis );
#else
	_SI = FP_OFF( buf );
	_ES = FP_SEG( buf );
	_CX = sjis;
#endif

	if( sjis < 256 )
		getfont_harf();
	else
		getfont_full();

#ifdef	LSI_C
	_asm_( "pop		si" );
#endif
}


/*-//-- 以下共通域 -----------------------------------------------------*/
/*-//-- 雑関数・・・(as ------------------------------------------------*/
int roundoff( double x )
{
	if( x >= 0 )
	{
		x += 0.5;
		floor( x );
	}
	else
	{
		x -= 0.5;
		ceil( x );
	}
	return( x );
}


/*-//-- Pixel set ------------------------------------------------------*/
void pset( unsigned int x, unsigned int y, int c )
{
	if( ( x < _XResolution ) && ( y < _YResolution ) )
		*point( x, y ) = c;
}


/*-//-- Line -----------------------------------------------------------*/
void line( int x1, int y1, int x2, int y2, int c )
{
	int		px, py;								/* 打つべき点			*/
	int		r;									/* 誤差レジスタ			*/
	int		dx, dy, direction, count;

	if( x1 > x2 )	{ SWAP( x1, x2 ); SWAP( y1, y2 ); }

	px = x1;
	py = y1;									/* 開始点				*/
	dx = x2 - x1;								/* デルタ				*/
	dy = y2 - y1;
	direction = 1;

	if( dy < 0 )
	{											/* 負の傾き				*/
		dy = -dy;
		direction = -1;
	}

	if( dx < dy )
	{											/* dy の方が大きい		*/
		count = dy + 1;
		r = dy >> 1;
		do
		{
			pset( px, py, c );
			py += direction;
			r += dx;

			if( r >= dy )
			{
				r -= dy;
				px++;
			}
		} while( --count );
	}
	else
	{											/* dx の方が大きい		*/
		count = dx + 1;
		r = dx >> 1;
		do
		{
			pset( px, py, c );
			px++;
			r += dy;

			if( r >= dx )
			{
				r -= dx;
				py += direction;
			}
		} while( --count );
	}
}


/*-//-- 水平ライン(x1,y1)を引く為のサブルーチン（xxx_fillにも使用する）-*/
#ifdef	LSI_C
/* Mar15/02 Ver1.01 : 386Assembler による書き直し→廃止
static void hline_sub( int x1, int y1, unsigned int xlen, int c )
{
	unsigned int	vp_rest;
	unsigned int	loopcounter;
	char far*		p;

	vp = point( x1, y1 );
	vp_rest = 0 - FP_OFF( vp );
	if( xlen >= vp_rest )
	{
		p = vp;

		for( loopcounter = vp_rest ; loopcounter != 0 ; loopcounter-- )
			*p++ = (char) c;

		vp = point( x1 + vp_rest, y1 );
		xlen -= vp_rest;
	}

	p = vp;
	for( loopcounter = xlen ; loopcounter != 0 ; loopcounter-- )
		*p++ = (char) c;
}
*/
static void hline_sub( int _x1, int _y1, unsigned int _xlen, int _c )
{
volatile	unsigned int	vp_rest;
volatile 	unsigned int	xlen = _xlen;
volatile 	int				x1 = _x1, y1 = _y1, c = _c;
	/* レジスタ変数の使用をやめさせて汎用レジスタを使用可能にする.		*/
	/* [bp-x].w で直接アクセスしている部分があるので, 変数の種類を増減	*/
	/* する際は要注意.													*/

	_asm_( "push	di" );
	/* "破壊してはいけない" レジスタ. dx, cx は関数パラメタに使用されて	*/
	/* いるので保存の必要はないだろう.									*/

	vp = point( x1, y1 );
	vp_rest = 0 - FP_OFF( vp );

	_asm_( "mov		ax, 2[vp_].w" );			/* ax = FP_SEG( vp );	*/
	_asm_( "mov		es, ax" );
	_asm_( "cld" );

	if( xlen >= vp_rest )
	{	/* １ラインがセグメントを跨ぐ場合は２回に分けて描画する			*/
		_asm_( "mov		di, [vp_].w" );
		_asm_( "mov		cx, [bp-10].w" );		/* [bp-10] == vp_rest	*/
		_asm_( "shr		cx, 2" );
		_asm_( "mov		ax, [bp-8].w" );		/* [bp-8] == c			*/
		_asm_( "mov		ah, al" );
		_asm_( "db		066h ,0c1h, 0e0h, 010h" );
												/* shl	eax, 16			*/
		_asm_( "mov		ax, [bp-8].w" );		/* [bp-8] == c			*/
		_asm_( "mov		ah, al" );
		_asm_( "db		0f3h, 066h, 0abh" );	/* rep stosd			*/
		_asm_( "mov		cx, [bp-10].w" );		/* [bp-10] == vp_rest	*/
		_asm_( "and		cx, 3" );
		_asm_( "rep		stosb" );

		vp = point( x1 + vp_rest, y1 );
		xlen -= vp_rest;
	}

	_asm_( "mov		di, [vp_].w" );
	_asm_( "mov		cx, [bp-2].w" );			/* [bp-2] == xlen		*/
	_asm_( "shr		cx, 2" );
	_asm_( "mov		ax, [bp-8].w" );			/* [bp-8] == c			*/
	_asm_( "mov		ah, al" );
	_asm_( "db		066h ,0c1h, 0e0h, 010h" );	/* shl	eax, 16			*/
	_asm_( "mov		ax, [bp-8].w" );			/* [bp-8] == c			*/
	_asm_( "mov		ah, al" );
	_asm_( "db		0f3h, 066h, 0abh" );		/* rep stosd			*/
	_asm_( "mov		cx, [bp-2].w" );			/* [bp-2] == xlen		*/
	_asm_( "and		cx, 3" );
	_asm_( "rep		stosb" );

	_asm_( "pop		di" );
}
#else
static void hline_sub( int x1, int y1, unsigned int xlen, int c )
{	/* di 保存はコードジェネレータが勝手に吐く. 他のレジスタは破壊可	*/
	unsigned int	vp_rest;

	vp = point( x1, y1 );
	vp_rest = 0 - FP_OFF( vp );

	_AX = FP_SEG( vp );
	__emit__( 0x8e, 0xc0 );						/* mov	es, ax			*/
	__emit__( 0xfc );							/* cld					*/

	if( xlen >= vp_rest )
	{	/* １ラインがセグメントを跨ぐ場合は２回に分けて描画する			*/
		_DI = FP_OFF( vp );
		_CX = vp_rest;
		__emit__( 0xc1, 0xe9, 0x02 );			/* shr	cx, 2			*/
		_AL = c;
		__emit__( 0x8a, 0xe0 );					/* mov	ah, al			*/
		__emit__( 0x66 ,0xc1, 0xe0, 0x10 );		/* shl	eax, 16			*/
		_AL = c;
		__emit__( 0x8a, 0xe0 );					/* mov	ah, al			*/
		__emit__( 0xf3, 0x66, 0xab );			/* rep stosd			*/
		_CX = vp_rest;
		__emit__( 0x83, 0xe1, 0x03 );			/* and	cx, 3			*/
		__emit__( 0xf3, 0xaa );					/* rep stosb			*/

		vp = point( x1 + vp_rest, y1 );
		xlen -= vp_rest;
	}

	_DI = FP_OFF( vp );
	_CX = xlen;
	__emit__( 0xc1, 0xe9, 0x02 );				/* shr	cx, 2			*/
	_AL = c;
	__emit__( 0x8a, 0xe0 );						/* mov	ah, al			*/
	__emit__( 0x66 ,0xc1, 0xe0, 0x10 );			/* shl	eax, 16			*/
	_AL = c;
	__emit__( 0x8a, 0xe0 );						/* mov	ah, al			*/
	__emit__( 0xf3, 0x66, 0xab );				/* rep stosd			*/
	_CX = xlen;
	__emit__( 0x83, 0xe1, 0x03 );				/* and	cx, 3			*/
	__emit__( 0xf3, 0xaa );						/* rep stosb			*/
}
#endif


void hline( int x1, int x2, int y, int c )
{
	if( x2 < x1 )	SWAP( x1, x2 );

	if( ( x1 >= (signed)_XResolution ) || ( x2 < 0 ) )
		return;

	if( x1 < 0 )					x1 = 0;
	if( x2 >= (signed)_XResolution )	x2 = _XResolution - 1;

	if( ( y >= 0 ) && ( y < _YResolution ) )
		hline_sub( x1, y, x2 - x1 + 1, c );
}


/*-//-- Box ------------------------------------------------------------*/
void box( struct polytops* tops, int c )
{
	line( tops->x[0], tops->y[0], tops->x[1], tops->y[1], c );
	line( tops->x[0], tops->y[0], tops->x[2], tops->y[2], c );
	line( tops->x[1], tops->y[1], tops->x[3], tops->y[3], c );
	line( tops->x[2], tops->y[2], tops->x[3], tops->y[3], c );
}


/* エッジ位置のセット for 塗りつぶし									*/
/* sign は０で「左」１で「右」を示す									*/
static void box_sub( int x1, int y1, int x2, int y2,
										int far* edge, int sign, int shift )
{
	int		px, r;
	int		dx, dy, direction, count;

	if( y1 == y2 )	return;
	/* Ｘ軸に水平な場合, エッジのセットは左右に立つラインに任せて戻る.	*/

	px = x1;
	direction = 1;

	if( y1 > y2 )
	{
		SWAP( x1, x2 );
		SWAP( y1, y2 );
	}
	dy = y2 - y1;
	dx = x2 - x1;

	if( dx < 0 )
	{											/* 負の傾き				*/
		dx = -dx;
		direction = -1;
	}

	if( dx < dy )
	{
		count = dy + 1;
		r = dy >> 1;
		do
		{
			edge[shift*2 + sign] = px;
			shift++;
			r += dx;

			if( r >= dy )
			{
				r -= dy;
				px += direction;
			}
		} while( --count );
	}
	else
	{
		count = dx + 1;
		r = dx >> 1;
		do
		{
			edge[shift*2 + sign] = px;
			px += direction;
			r += dy;

			if( r >= dx )
			{
				r -= dx;
				shift++;
			}
		} while( --count );
	}
}


void boxfill( struct polytops* tops, int c )
{
	int			i, j;
	int far*	edge;

	for( i = 0 ; i < 3 ; i++ )					/* sort					*/
	{
		for( j = i + 1; j <= 3 ; j++ )
		{
			if( tops->y[i] > tops->y[j] )
			{
				SWAP( tops->x[i], tops->x[j] );
				SWAP( tops->y[i], tops->y[j] );
			}
		}
	}
	for( i = 0 ; i < 3 ; i++ )
	{
		if( ( tops->y[i] == tops->y[i+1] ) && ( tops->x[i] > tops->x[i+1] ) )
		{
			SWAP( tops->x[i], tops->x[i+1] );
			SWAP( tops->y[i], tops->y[i+1] );
		}
	}

	edge = (int far*)farmalloc( ( tops->y[3] - tops->y[0] + 1 ) << 2 );
	if( !edge )
	{
		fprintf( stderr, "Can't alloc on function \"boxfill\".\n" );
		return;
	}

	box_sub( tops->x[0], tops->y[0], tops->x[1], tops->y[1], edge, 1, 0 );
	box_sub( tops->x[0], tops->y[0], tops->x[2], tops->y[2], edge, 0, 0 );
	box_sub( tops->x[1], tops->y[1], tops->x[3], tops->y[3], edge, 1, tops->y[1] - tops->y[0] );
	box_sub( tops->x[2], tops->y[2], tops->x[3], tops->y[3], edge, 0, tops->y[2] - tops->y[0] );

	j = tops->y[3] - tops->y[0];
	for( i = 0 ; i <= j ; i++ )
		hline( edge[i*2], edge[i*2+1], tops->y[0] + i, c );

	farfree( edge );
}


void rectanglefill( int x1, int y1, int x2, int y2, int c )
{
	struct polytops	tops;

	tops.x[0] = tops.x[2] = x1;
	tops.x[1] = tops.x[3] = x2;
	tops.y[0] = tops.y[1] = y1;
	tops.y[2] = tops.y[3] = y2;
	boxfill( &tops, c );
}


/*-//-- Circle ---------------------------------------------------------*/
void circlethick( int cx, int cy, int ri, int ro, int c )
{
	int			x, y, f;
	int			i;
	int far*	edgei;
	int far*	edgeo;

	edgei = (int far*)farmalloc( ( ro + 1 ) << 2 );
	edgeo = (int far*)farmalloc( ( ro + 1 ) << 2 );
	if( !edgei || !edgeo )
	{
		fprintf( stderr, "Can't alloc on function \"circlethick\".\n" );
		if( edgei )	farfree( edgei );
		if( edgeo )	farfree( edgeo );
		return;
	}
	for( i = 0 ; i <= ro ; i++ )				/* 内側を初期化			*/
		edgei[i*2] = edgei[i*2+1] = 0;			/* 外側は不要			*/

	x = ri;										/* 内側円				*/
	y = 0;
	f = -2 * ri + 3;
	while( x >= y )
	{
		edgei[y * 2    ] = cx - x;				/* r4					*/
		edgei[y * 2 + 1] = cx + x;				/* r1					*/
		if( !edgei[x * 2    ] )
			 edgei[x * 2    ] = cx - y;			/* r3					*/
		if( !edgei[x * 2 + 1] )
			 edgei[x * 2 + 1] = cx + y;			/* r2					*/
	/* 1/4π～3/4π，5/4π～7/4π の範囲では最初の値だけを記録する		*/
	/* ようにしないと，半径が約１小さくなってしまう．					*/

		if( f >= 0 )
			f -= --x * 4;
		f += ++y * 4 + 2;
	}

	x = ro;										/* 外側円				*/
	y = 0;
	f = -2 * ro + 3;
	while( x >= y )
	{
		edgeo[y * 2 + 1] = cx + x;				/* r1					*/
		edgeo[x * 2 + 1] = cx + y;				/* r2					*/
		edgeo[x * 2    ] = cx - y;				/* r3					*/
		edgeo[y * 2    ] = cx - x;				/* r4					*/

		if( f >= 0 )
			f -= --x * 4;
		f += ++y * 4 + 2;
	}

	/* fill 部分本体	*/
	for( i = 0 ; i <= ro ; i++ )
	{
		if( ( edgei[i*2] == 0 ) && ( edgei[i*2+1] == 0 ) )
		{
			hline( edgeo[i*2], edgeo[i*2+1], cy + i, c );
			hline( edgeo[i*2], edgeo[i*2+1], cy - i, c );
		}
		else
		{
			hline( edgeo[i*2  ], edgei[i*2  ], cy + i, c );
			hline( edgeo[i*2  ], edgei[i*2  ], cy - i, c );
			hline( edgei[i*2+1], edgeo[i*2+1], cy + i, c );
			hline( edgei[i*2+1], edgeo[i*2+1], cy - i, c );
		}
	}

	farfree( edgeo );
	farfree( edgei );
}


/*-//-- Arc ------------------------------------------------------------*/
static void arc_endcoordinates( int* sx, int* sy, int* ex, int* ey,
											double rs, double re, int r )
{
	double		rslt;
	double		sinrs, sinre;

	sinrs = sin( rs );
	sinre = sin( re );							/* とりあえず記録		*/
	if( fabs( sinrs ) <= rad45 )				/* 開始座標				*/
	{
		rslt = sinrs * r;
		*sy = roundoff( rslt );
		*sx = roundoff( sqrt( (long)r*r - rslt*rslt ) );
		if( cos( rs ) < 0 )		*sx *= -1;
	}
	else
	{
		rslt = cos( rs ) * r;
		*sx = roundoff( rslt );
		*sy = roundoff( sqrt( (long)r*r - rslt*rslt ) );
		if( rs > PI )			*sy *= -1;
	}
	if( fabs( sinre ) <= rad45 )				/* 終了座標				*/
	{
		rslt = sinre * r;
		*ey = roundoff( rslt );
		*ex = roundoff( sqrt( (long)r*r - rslt*rslt ) );
		if( cos( re ) < 0 )		*ex *= -1;
	}
	else
	{
		rslt = cos( re ) * r;
		*ex = roundoff( rslt );
		*ey = roundoff( sqrt( (long)r*r - rslt*rslt ) );
		if( re > PI )			*ey *= -1;
	}
}


#pragma warn	-par			/* 変数○×が使用されていない  ←抑制	*/
static void src_sub_edge( int x, int dummy1, int dummy2,
											int dx, int dy, int far* edge )
{	edge[dy * 2 + dx] = x;	}
#pragma warn	.par


static void arc_subn( int cx, int cy, double rs, double re,
											int r, int c, int far* edge )
{
	int		flag[8];		/* 0 : none, 1 : full, 2 : start, 3 : end	*/
	int		x, y, f;
	int		slim, elim;
	int		i;
	double	sinrs, sinre;
	void	( *setdat )();

	if( edge == NULL )	setdat = pset;
	else				setdat = src_sub_edge;
	/* edge が設定されていれば edge 設定ルーチンへ，null なら pset へ
	   飛ぶようにする．Pascal 型呼出しをしなければ pset 呼び出し時引数
	   うしろ３つは問題なく捨てられる．									*/

	sinrs = sin( rs );
	sinre = sin( re );							/* とりあえず記録		*/
	if( fabs( sinrs ) <= rad45 )				/* 1 / 2^1/2			*/
		slim = roundoff( sinrs * r );
	else
		slim = roundoff( cos( rs ) * r );		/* 開始段				*/
	if( fabs( sinre ) <= rad45 )
		elim = abs( roundoff( sinre * r ) );
	else
		elim = abs( roundoff( cos( re ) * r ) );/* 終了段				*/

	for( i = 0 ; i < 8 ; i++ )				flag[i]  = 1;
	i = (int)floor( rs / deg2rad( 45 ) );		/* 開始点フラグセット	*/
	if( fmod( rs, deg2rad( 45 ) ) != 0 )	flag[i] += 2;
	for( i-- ; i >= 0 ; i-- )				flag[i]  = 0;
	i = (int)floor( re / deg2rad( 45 ) );		/* 終了点フラグセット	*/
	if( fmod( re, deg2rad( 45 ) ) != 0 )	flag[i] += 4;
	else									flag[i]  = 0;
	for( i++ ; i <= 7 ; i++ )				flag[i]  = 0;

	x = r;
	y = 0;
	f = -2 * r + 3;
	while( x >= y )
	{
		if( !( ( flag[5] == 0 ) || ( ( ( flag[5] & 2 ) == 2 ) && ( -y < slim ) ) || ( ( ( flag[5] & 4 ) == 4 ) && (  y < elim ) ) ) )
			setdat( cx - y, cy - x, c, 0, r - x, edge );	/* r6		*/
		if( !( ( flag[6] == 0 ) || ( ( ( flag[6] & 2 ) == 2 ) && (  y < slim ) ) || ( ( ( flag[6] & 4 ) == 4 ) && (  y > elim ) ) ) )
			setdat( cx + y, cy - x, c, 1, r - x, edge );	/* r7		*/
		if( !( ( flag[4] == 0 ) || ( ( ( flag[4] & 2 ) == 2 ) && ( -y > slim ) ) || ( ( ( flag[4] & 4 ) == 4 ) && (  y > elim ) ) ) )
			setdat( cx - x, cy - y, c, 0, r - y, edge );	/* r5		*/
		if( !( ( flag[7] == 0 ) || ( ( ( flag[7] & 2 ) == 2 ) && ( -y < slim ) ) || ( ( ( flag[7] & 4 ) == 4 ) && (  y < elim ) ) ) )
			setdat( cx + x, cy - y, c, 1, r - y, edge );	/* r8		*/
		if( !( ( flag[3] == 0 ) || ( ( ( flag[3] & 2 ) == 2 ) && (  y > slim ) ) || ( ( ( flag[3] & 4 ) == 4 ) && (  y < elim ) ) ) )
			setdat( cx - x, cy + y, c, 0, r + y, edge );	/* r4		*/
		if( !( ( flag[0] == 0 ) || ( ( ( flag[0] & 2 ) == 2 ) && (  y < slim ) ) || ( ( ( flag[0] & 4 ) == 4 ) && (  y > elim ) ) ) )
			setdat( cx + x, cy + y, c, 1, r + y, edge );	/* r1		*/
		if( !( ( flag[2] == 0 ) || ( ( ( flag[2] & 2 ) == 2 ) && ( -y > slim ) ) || ( ( ( flag[2] & 4 ) == 4 ) && (  y > elim ) ) ) )
			setdat( cx - y, cy + x, c, 0, r + x, edge );	/* r3		*/
		if( !( ( flag[1] == 0 ) || ( ( ( flag[1] & 2 ) == 2 ) && (  y > slim ) ) || ( ( ( flag[1] & 4 ) == 4 ) && (  y < elim ) ) ) )
			setdat( cx + y, cy + x, c, 1, r + x, edge );	/* r2		*/

		if( f >= 0 )
			f -= --x * 4;
		f += ++y * 4 + 2;
	}
}


static void arc_subr( int cx, int cy, double rs, double re,
											int r, int c, int far* edge )
{
	int		flag[8];		/* 0 : none, 1 : full, 2 : start, 3 : end	*/
	int		x, y, f;
	int		slim, elim;
	int		i;
	double	sinrs, sinre;
	void	( *setdat )();

	if( edge == NULL )	setdat = pset;
	else				setdat = src_sub_edge;
	/* edge が設定されていれば edge 設定ルーチンへ，null なら pset へ
	   飛ぶようにする．Pascal 型呼出しをしなければ pset 呼び出し時引数
	   うしろ３つは問題なく捨てられる．									*/

	sinrs = sin( rs );
	sinre = sin( re );							/* とりあえず記録		*/
	if( fabs( sinrs ) <= rad45 )				/* 1 / 2^1/2			*/
		slim = roundoff( sinrs * r );
	else
		slim = roundoff( cos( rs ) * r );		/* 開始段				*/
	if( fabs( sinre ) <= rad45 )
		elim = roundoff( sinre * r );
	else
		elim = roundoff( cos( re ) * r );		/* 終了段				*/

	for( i = 0 ; i < 8 ; i++ )				flag[i] = 0;
	i = (int)floor( rs / deg2rad( 45 ) );		/* 開始点フラグセット	*/
	if( fmod( rs, deg2rad( 45 ) ) != 0 )	flag[i] += 2;
	else									flag[i]  = 1;
	for( i++ ; i <= 7 ; i++ )				flag[i]  = 1;
	i = (int)floor( re / deg2rad( 45 ) );		/* 終了点フラグセット	*/
	if( fmod( re, deg2rad( 45 ) ) != 0 )	flag[i] += 4;
	for( i-- ; i >= 0 ; i-- )				flag[i]  = 1;

	x = r;
	y = 0;
	f = -2 * r + 3;
	while( x >= y )
	{
		if( ( flag[5] == 1 ) || ( ( ( flag[5] & 2 ) == 2 ) && ( -y >= slim ) ) || ( ( ( flag[5] & 4 ) == 4 ) && ( -y <= elim ) ) )
			setdat( cx - y, cy - x, c, 0, r - x, edge );	/* r6		*/
		if( ( flag[6] == 1 ) || ( ( ( flag[6] & 2 ) == 2 ) && (  y >= slim ) ) || ( ( ( flag[6] & 4 ) == 4 ) && (  y <= elim ) ) )
			setdat( cx + y, cy - x, c, 1, r - x, edge );	/* r7		*/
		if( ( flag[4] == 1 ) || ( ( ( flag[4] & 2 ) == 2 ) && ( -y <= slim ) ) || ( ( ( flag[4] & 4 ) == 4 ) && ( -y >= elim ) ) )
			setdat( cx - x, cy - y, c, 0, r - y, edge );	/* r5		*/
		if( ( flag[7] == 1 ) || ( ( ( flag[7] & 2 ) == 2 ) && ( -y >= slim ) ) || ( ( ( flag[7] & 4 ) == 4 ) && ( -y <= elim ) ) )
			setdat( cx + x, cy - y, c, 1, r - y, edge );	/* r8		*/
		if( ( flag[3] == 1 ) || ( ( ( flag[3] & 2 ) == 2 ) && (  y <= slim ) ) || ( ( ( flag[3] & 4 ) == 4 ) && (  y >= elim ) ) )
			setdat( cx - x, cy + y, c, 0, r + y, edge );	/* r4		*/
		if( ( flag[0] == 1 ) || ( ( ( flag[0] & 2 ) == 2 ) && (  y >= slim ) ) || ( ( ( flag[0] & 4 ) == 4 ) && (  y <= elim ) ) )
			setdat( cx + x, cy + y, c, 1, r + y, edge );	/* r1		*/
		if( ( flag[2] == 1 ) || ( ( ( flag[2] & 2 ) == 2 ) && ( -y <= slim ) ) || ( ( ( flag[2] & 4 ) == 4 ) && ( -y >= elim ) ) )
			setdat( cx - y, cy + x, c, 0, r + x, edge );	/* r3		*/
		if( ( flag[1] == 1 ) || ( ( ( flag[1] & 2 ) == 2 ) && (  y <= slim ) ) || ( ( ( flag[1] & 4 ) == 4 ) && (  y >= elim ) ) )
			setdat( cx + y, cy + x, c, 1, r + x, edge );	/* r2		*/

		if( f >= 0 )
			f -= --x * 4;
		f += ++y * 4 + 2;
	}
}


void arcthick( int cx, int cy, double rs, double re, int ri, int ro, int c )
{
	int			isx, isy, iex, iey, osx, osy, oex, oey;
	int 		far* edgei, far* edgeo;
	int			i, j;
	int			fy;

	if( rs < 0 )	rs += PI * 2;
	if( re < 0 )	re += PI * 2;

	fy = ro - ri;

	edgei = (int far*)farmalloc( ( ro * 2 + 1 ) << 2 );
	edgeo = (int far*)farmalloc( ( ro * 2 + 1 ) << 2 );
	if( !edgei || !edgeo )
	{
		fprintf( stderr, "Can't alloc on function \"arcthick\".\n" );
		if( edgei )	farfree( edgei );
		if( edgeo )	farfree( edgeo );
		return;
	}

	j = ro * 2 + 1;
	for( i = 0 ; i < j ; i++ )
	{
		edgei[i*2] = edgei[i*2+1] = -32768;
		edgeo[i*2] = edgeo[i*2+1] = -32768;
	}											/* edge clear			*/

	/* 弧部分							*/
	if( rs <= re )								/* normal				*/
	{
		arc_subn( cx, cy, rs, re, ro, c, edgeo );
		arc_subn( cx, cy, rs, re, ri, c, &edgei[fy*2] );
	}
	else										/* reverse				*/
	{
		arc_subr( cx, cy, rs, re, ro, c, edgeo );
		arc_subr( cx, cy, rs, re, ri, c, &edgei[fy*2] );
	}

	/* 弧の終端を接続					*/
	arc_endcoordinates( &osx, &osy, &oex, &oey, rs, re, ro );
	arc_endcoordinates( &isx, &isy, &iex, &iey, rs, re, ri );	/* ri+1 */
												/* 端点座標計算			*/
	switch( (int)floor( rs / deg2rad( 90 ) ) )
	{
		case 0:	box_sub( cx + isx, cy + isy, cx + osx, cy + osy, edgeo, 1, ro + isy );
				break;
		case 1:	box_sub( cx + isx, cy + isy, cx + osx, cy + osy, edgei, 0, ro + isy );
				break;
		case 2:	if( rs != PI )
					box_sub( cx + osx, cy + osy, cx + isx, cy + isy, edgeo, 0, ro + osy );
				break;
		case 3:	box_sub( cx + osx, cy + osy, cx + isx, cy + isy, edgei, 1, ro + osy );
	}
	switch( (int)floor( re / deg2rad( 90 ) ) )
	{
		case 0:	if( re != 0 )
					box_sub( cx + iex, cy + iey, cx + oex, cy + oey, edgei, 1, ro + iey );
				break;
		case 1:	box_sub( cx + iex, cy + iey, cx + oex, cy + oey, edgeo, 0, ro + iey );
				break;
		case 2:	box_sub( cx + oex, cy + oey, cx + iex, cy + iey, edgei, 0, ro + oey );
				break;
		case 3:	box_sub( cx + oex, cy + oey, cx + iex, cy + iey, edgeo, 1, ro + oey );
	}

	/* fill 部分本体	*/
	j = ro * 2 + 1;
	for( i = 0 ; i < j ; i++ )
	{
		if( ( edgei[i*2  ] == -32768 ) && ( edgei[i*2+1] == -32768 ) )
		{
			if( ( edgeo[i*2  ] != -32768 ) && ( edgeo[i*2+1] != -32768 ) )
				hline( edgeo[i*2  ], edgeo[i*2+1], cy - ro + i, c );
		}
		else
		{
			if( ( edgeo[i*2  ] != -32768 ) && ( edgei[i*2  ] != -32768 ) )
				hline( edgeo[i*2  ], edgei[i*2  ], cy - ro + i, c );
			if( ( edgei[i*2+1] != -32768 ) && ( edgeo[i*2+1] != -32768 ) )
				hline( edgei[i*2+1], edgeo[i*2+1], cy - ro + i, c );
		}
	}

	farfree( edgeo );
	farfree( edgei );

	if( rs <= re )								/* normal				*/
		arc_subn( cx, cy, rs, re, ri, c, NULL );
	else										/* reverse				*/
		arc_subr( cx, cy, rs, re, ri, c, NULL );
}


/*-//-- フォントパターンの画面書き込み ---------------------------------*/
void put_font( int x, int y, unsigned int sjis, int bgcol, int col )
{
	int				ix, iy, c;
	unsigned char	fontbuf[16*2];

	get_font( sjis, fontbuf );

	vp = point( x, y );

	if( sjis < 256 )
	{
		for( iy = 0 ; iy < 16 ; iy++ )
		{
			c = fontbuf[ iy ];
			for( ix = 0 ; ix < 8 ; ix++ )
			{
				if( c & 0x80 )
					*vp = col;
				else if( bgcol != -1 )
					*vp = bgcol;
				c <<= 1;

				vp++;
				if( FP_OFF( vp ) == 0 )			/* ページを跨いだ		*/
					point( x + ix + 1, y + iy );
			}
			vp += byteperline - 8;				/* 1dot 下に移動		*/
			if( (long)FP_OFF( vp ) <= byteperline - 8 )
				point( x , y + iy +1 );			/* ページを跨いだ		*/
		}
	}
	else
	{
		for( iy = 0 ; iy < 16 ; iy++ )
		{
			c = fontbuf[ iy * 2 ] * 256 + fontbuf[ iy * 2 + 1 ];
			for( ix = 0 ; ix < 16 ; ix++ )
			{
				if( c & 0x8000 )
					*vp = col;
				else if( bgcol != -1 )
					*vp = bgcol;
				c <<= 1;

				vp++;
				if( vp == 0 )					/* ページを跨いだ		*/
					point( x + ix + 1, y + iy );
			}
			vp += byteperline - 16;				/* 1dot 下に移動		*/
			if( (long)FP_OFF( vp ) <= byteperline - 16 )
				point( x , y + iy +1 );			/* ページを跨いだ		*/
		}
	}
}


/*-//-- 文字列の画面書き込み -------------------------------------------*/
void put_string( int x, int y, unsigned char* s, int bgcol, int col )
{
	unsigned int	c;

	while( *s )
	{
		if( iskanji( *s ) )
		{
			c = ( s[0] << 8 ) | s[1];
			s += 2;
			put_font( x, y, c, bgcol, col );
			x += 16;
		}
		else
		{
			c = *s++;
			put_font( x, y, c, bgcol, col );
			x += 8;
		}
	}
}


/*-//-- VRAM Clear -----------------------------------------------------*/
void vramclear( int pal )
{
	struct polytops	tops;

	tops.x[0] = 0;
	tops.x[1] = _XResolution - 1;
	tops.x[2] = 0;
	tops.x[3] = _XResolution - 1;
	tops.y[0] = 0;
	tops.y[1] = 0;
	tops.y[2] = _YResolution - 1;
	tops.y[3] = _YResolution - 1;

	set_rwplane( 1 );
	boxfill( &tops, pal );						/* 裏					*/
	set_rwplane( 0 );
	boxfill( &tops, pal );						/* 表					*/
	set_viewplane( 0 );
}
