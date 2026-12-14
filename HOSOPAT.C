/* HOSop AT			Ver1.01		by Masami.H		Mar15/02				*/
/*-//-------------------------------------------------------------------*/
/* 細かい小数演算でまとめられる部分が残っているが, 大した速度向上が		*/
/* 見込めない上に見通しが悪くなるだけなので捨てる. 三角関数も fldpi と	*/
/* fsincos でまとめてみたが大して変わらないのでこれも捨てる.			*/
/*-//-------------------------------------------------------------------*/
/* FrameCenterX/Y 定数と各オブジェクトの倍率を変えれば高解像度でも		*/
/* 描けるようになる. そのために計算で描いているのだが・・・				*/
/* modechange() 関数に渡す引数を変えれば解像度が変わるが, 必ず 256color	*/
/* モードを指定すること. また, VRAM は２画面分の容量を必要とする.		*/
/* 2Mbytes のカードで 1280*1024 とか無茶なことは避けるべし.				*/
/*-//-------------------------------------------------------------------*/
/* Ver1.01 Mar15/02														*/
/* どうも VESA1.x ではパレット変更の度に VSYNC 待ちが入るらしい.		*/
/* ってわけで一気に変更するようにしてみた.								*/
/* とりあえず旧 SetPaletteM は廃止.										*/
/*-//-------------------------------------------------------------------*/

/*
 * HOSOPAT.C
 *
 * Copyright (c) 2000 and 2002 by Masami.H
 * Current author identification (2026): Masami.H.M
 *
 * SPDX-License-Identifier: MIT
 *
 * MIT License
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL
 * THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

#include	<stdio.h>
#include	<conio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<dos.h>
#include	<math.h>
#include	<jctype.h>
#include	"grplib.h"


/*-//-- 定数類 ---------------------------------------------------------*/
#define	FrameCenterX	320
#define	FrameCenterY	240

#define	startangle	-0.25						/* ←↑角の開始角度		*/
#define	startmag	0.25						/* 開始倍率				*/
#define	objectstep	0.015625					/* 描画進行倍率			*/
/* 0.000244140625 0.00048828125 0.0009765625 0.001953125				*/
/* 0.00390625 0.0078125, 0.015625, 0.03125 ... 0.25 の約数であること	*/
#define	driftstep	0.020						/* 色調遷移速度			*/
/* 1.000 の約数であること												*/


#define	_PBlack			0						/* パレット関係			*/
#define	_PWhite			1						/* 黒だけは０から動かさ	*/
#define	_PSotowaku		2						/* ない方が無難のよう	*/
#define	_PNakawaku		3						/* _PMaxnumber には使用	*/
#define	_PUchiwaku		4						/* した最大のパレット番	*/
#define	_PShirokaku		5						/* 号+1 を指定する		*/
#define	_PLogo			6
#define	_PMoyou			7
#define	_PSotoline		8
#define	_PMaxnumber		8+1

/*-//-- 変数類 ---------------------------------------------------------*/
int		object021f = 0;							/* 2 と 7 共通			*/
int		object031f = 0;							/* 3 と 5 共通			*/
int		object014f = 0;
int		object041f = 0;							/* 4 と 6 共通			*/
int		object_complete = 0;
int		type0 = 0;								/* 青系統				*/


/*-//-- 雑関数 ---------------------------------------------------------*/
#define	keyclear()			( bdos( 0x0c, 0x00, 0x00 ) )
												/* キーバッファクリア	*/
char getch6()
{
	return( bdos( 0x06, 0xff, 0x00 ) );
	/* No wait, No check 直接コンソール入力								*/
}


void inkeywait()
{
	keyclear();
	while( !getch6() );
}


void delayv( int count )
{
	for( ; count > 0 ; count-- )
		wait_vsync();
}


void putg( int x, int y, unsigned char* s, int col, int wait )
{
	int		i;

	while( *s )
	{
		put_font( x, y, *s, _PBlack, col );
		/* 半角/背景黒しか表示しないからこれで良いだろう				*/
		s++;
		x += 8;

		for( i = 0 ; i < wait ; i++ )
			wait_vsync();
	}
}


/*-//-- パレット操作 ---------------------------------------------------*/
static	unsigned char	Palettes[768];
void SetPaletteM( int pal, int r, int g, int b )
{
	int		i;

	i = pal * 3;
	if( type0 )
	{
		Palettes[i  ] = (unsigned char) b;
		Palettes[i+1] = (unsigned char) g;
		Palettes[i+2] = (unsigned char) r;
	}
	else
	{
		Palettes[i  ] = (unsigned char) r;
		Palettes[i+1] = (unsigned char) g;
		Palettes[i+2] = (unsigned char) b;
	}
}

void ChangePalettesM()
{
	while(  ( inp( 0x03da ) & 0x08 ) );			/* VSYNC 終了まで待ち	*/
	set_pals( MK_FP( FP_SEG( Palettes ), FP_OFF( Palettes ) ), 0, _PMaxnumber );
	while( !( inp( 0x03da ) & 0x08 ) );			/* VSYNC 発生まで待ち	*/
}


/*-//-- フレーム -------------------------------------------------------*/
static	int		plane = 0;
void frameReset()
{
	set_viewplane( plane & 1 );
	plane++;
	set_rwplane( plane & 1 );

	if( object021f == 0 )
		rectanglefill( FrameCenterX - 152, FrameCenterY - 152,
							FrameCenterX + 152, FrameCenterY + 152, _PBlack );
	/* 外枠の外側部分を潰す．外枠完成後(object014f)は不要だが，裏画面に
		残ってしまうため次のフラグ(object021f)が立つまで生かす			*/

	line( FrameCenterX - 288, FrameCenterY,
			FrameCenterX - 133, FrameCenterY, _PWhite );
	line( FrameCenterX + 133, FrameCenterY,
			FrameCenterX + 288, FrameCenterY, _PWhite );
	line( FrameCenterX, FrameCenterY - 192,
			FrameCenterX, FrameCenterY - 133, _PWhite );
	line( FrameCenterX, FrameCenterY + 133,
			FrameCenterX, FrameCenterY + 192, _PWhite );
}


/*-//-- 外枠 -----------------------------------------------------------*/
static float	object01_angle = startangle + objectstep;
void object011()
{												/* 外枠線				*/
	int			c0, s0;
	float		mag;
struct
	polytops	tops;

	mag  = 186 * ( object01_angle + startmag );

	c0 = (int)( cos( object01_angle * PI ) * mag );
	s0 = (int)( sin( object01_angle * PI ) * mag );

	tops.x[0] = FrameCenterX + c0;
	tops.x[1] = FrameCenterX - s0;
	tops.x[2] = FrameCenterX - c0;
	tops.x[3] = FrameCenterX + s0;
	tops.y[0] = FrameCenterY + s0;
	tops.y[1] = FrameCenterY + c0;
	tops.y[2] = FrameCenterY - s0;
	tops.y[3] = FrameCenterY - c0;
	boxfill( &tops, _PSotowaku );				/* 内部塗りつぶし		*/

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX - s0, FrameCenterY + c0, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - c0, FrameCenterY - s0, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX + s0, FrameCenterY - c0, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + c0, FrameCenterY + s0, _PWhite );
												/* 外枠					*/
}


void object012()
{												/* 外枠角外線			*/
	int		c0, s0, c1, s1, c2, s2;
	float	mag, mag2;

	mag  = 187 * ( object01_angle + startmag );
	mag2 =  26 * ( object01_angle + startmag );

	c0 = (int)( cos( object01_angle * PI ) * mag );
	s0 = (int)( sin( object01_angle * PI ) * mag );
	c1 = (int)( cos( ( object01_angle + 0.75 ) * PI ) * mag2 );
	s1 = (int)( sin( ( object01_angle + 0.75 ) * PI ) * mag2 );
	c2 = (int)( cos( ( object01_angle - 0.75 ) * PI ) * mag2 );
	s2 = (int)( sin( ( object01_angle - 0.75 ) * PI ) * mag2 );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c1, FrameCenterY + s0 + s1, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s1, FrameCenterY + c0 + c1, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c1, FrameCenterY - s0 - s1, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s1, FrameCenterY - c0 - c1, _PWhite );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c2, FrameCenterY + s0 + s2, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s2, FrameCenterY + c0 + c2, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c2, FrameCenterY - s0 - s2, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s2, FrameCenterY - c0 - c2, _PWhite );
}


void object013()
{												/* 外枠角内線			*/
	int		c0, s0, c1, s1, c2, s2;
	float	mag, mag2;

	mag  = 185 * ( object01_angle + startmag );
	mag2 =  24 * ( object01_angle + startmag );

	c0 = (int)( cos( object01_angle * PI ) * mag );
	s0 = (int)( sin( object01_angle * PI ) * mag );
	c1 = (int)( cos( ( object01_angle + 0.75 ) * PI ) * mag2 );
	s1 = (int)( sin( ( object01_angle + 0.75 ) * PI ) * mag2 );
	c2 = (int)( cos( ( object01_angle - 0.75 ) * PI ) * mag2 );
	s2 = (int)( sin( ( object01_angle - 0.75 ) * PI ) * mag2 );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c1, FrameCenterY + s0 + s1, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s1, FrameCenterY + c0 + c1, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c1, FrameCenterY - s0 - s1, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s1, FrameCenterY - c0 - c1, _PWhite );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c2, FrameCenterY + s0 + s2, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s2, FrameCenterY + c0 + c2, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c2, FrameCenterY - s0 - s2, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s2, FrameCenterY - c0 - c2, _PWhite );

	if( object01_angle < 0.75 )
	{
		if( object01_angle > 0.0625 )
			object031f = 1;						/* object3 描画開始		*/
		object01_angle += objectstep;
	}
	else
		object014f = 1;							/* object14 描画開始	*/
}


void object014()
{												/* 外枠中心線			*/
	line( FrameCenterX - 130, FrameCenterY,
			FrameCenterX + 130, FrameCenterY, _PWhite );
	line( FrameCenterX, FrameCenterY - 130,
			FrameCenterX, FrameCenterY + 130, _PSotoline );
}


/*-//-- 中枠 -----------------------------------------------------------*/
static float	object02_angle = startangle + objectstep;
void object021()
{												/* 中枠潰し				*/
	int			c0, s0;
	float		mag;
struct
	polytops	tops;

	mag  = 97 * ( object02_angle + startmag );

	c0 = (int)( cos( object02_angle * PI ) * mag );
	s0 = (int)( sin( object02_angle * PI ) * mag );

	tops.x[0] = FrameCenterX + c0;
	tops.x[1] = FrameCenterX - s0;
	tops.x[2] = FrameCenterX - c0;
	tops.x[3] = FrameCenterX + s0;
	tops.y[0] = FrameCenterY + s0;
	tops.y[1] = FrameCenterY + c0;
	tops.y[2] = FrameCenterY - s0;
	tops.y[3] = FrameCenterY - c0;
	boxfill( &tops, _PNakawaku );				/* 内部塗りつぶし		*/
}


void object022()
{												/* 中枠線				*/
	int		c0, s0;
	float	mag;

	mag  = 97 * ( object02_angle + startmag );

	c0 = (int)( cos( object02_angle * PI ) * mag );
	s0 = (int)( sin( object02_angle * PI ) * mag );

	line( FrameCenterX + c0, FrameCenterY + s0,	/* ←					*/
			FrameCenterX - s0, FrameCenterY + c0, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0, /* ↑					*/
			FrameCenterX - c0, FrameCenterY - s0, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0, /* →					*/
			FrameCenterX + s0, FrameCenterY - c0, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,	/* ↓					*/
			FrameCenterX + c0, FrameCenterY + s0, _PWhite );
												/* 中枠					*/
}


void object023()
{												/* 中枠角外線			*/
	int		c0, s0, c1, s1, c2, s2;
	float	mag, mag2;

	mag  = 98 * ( object02_angle + startmag );
	mag2 = 19 * ( object02_angle + startmag );

	c0 = (int)( cos( object02_angle * PI ) * mag );
	s0 = (int)( sin( object02_angle * PI ) * mag );
	c1 = (int)( cos( ( object02_angle + 0.75 ) * PI ) * mag2 );
	s1 = (int)( sin( ( object02_angle + 0.75 ) * PI ) * mag2 );
	c2 = (int)( cos( ( object02_angle - 0.75 ) * PI ) * mag2 );
	s2 = (int)( sin( ( object02_angle - 0.75 ) * PI ) * mag2 );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c1, FrameCenterY + s0 + s1, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s1, FrameCenterY + c0 + c1, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c1, FrameCenterY - s0 - s1, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s1, FrameCenterY - c0 - c1, _PWhite );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c2, FrameCenterY + s0 + s2, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s2, FrameCenterY + c0 + c2, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c2, FrameCenterY - s0 - s2, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s2, FrameCenterY - c0 - c2, _PWhite );
}


void object024()
{												/* 中枠角内線			*/
	int		c0, s0, c1, s1, c2, s2;
	float	mag, mag2;

	mag  = 96 * ( object02_angle + startmag );
	mag2 = 17 * ( object02_angle + startmag );

	c0 = (int)( cos( object02_angle * PI ) * mag );
	s0 = (int)( sin( object02_angle * PI ) * mag );
	c1 = (int)( cos( ( object02_angle + 0.75 ) * PI ) * mag2 );
	s1 = (int)( sin( ( object02_angle + 0.75 ) * PI ) * mag2 );
	c2 = (int)( cos( ( object02_angle - 0.75 ) * PI ) * mag2 );
	s2 = (int)( sin( ( object02_angle - 0.75 ) * PI ) * mag2 );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c1, FrameCenterY + s0 + s1, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s1, FrameCenterY + c0 + c1, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c1, FrameCenterY - s0 - s1, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s1, FrameCenterY - c0 - c1, _PWhite );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX + c0 + c2, FrameCenterY + s0 + s2, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - s0 - s2, FrameCenterY + c0 + c2, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX - c0 - c2, FrameCenterY - s0 - s2, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + s0 + s2, FrameCenterY - c0 - c2, _PWhite );

	if( object02_angle < 0.75 )
		object02_angle += objectstep;
	else
		object_complete = 1;
}


void object025()
{												/* 中枠模様				*/
	int		c0, s0;
	float	mag;

	mag  = 97 * ( object02_angle + startmag );

	c0 = (int)( cos( object02_angle * PI ) * mag );
	s0 = (int)( sin( object02_angle * PI ) * mag );

	line( FrameCenterX + ( c0 - s0 ) / 4, FrameCenterY + ( s0 + c0 ) / 4,
		FrameCenterX - ( s0 * 3 + c0 ) / 4, FrameCenterY + ( c0 * 3 - s0 ) / 4,
		_PMoyou );	/* 左縦線	*/
	line( FrameCenterX - ( c0 - s0 ) / 4, FrameCenterY - ( s0 + c0 ) / 4,
		FrameCenterX + ( s0 * 3 + c0 ) / 4, FrameCenterY - ( c0 * 3 - s0 ) / 4,
		_PMoyou );	/* 右縦線	*/
	line( FrameCenterX - ( s0 + c0 ) / 4, FrameCenterY + ( c0 - s0 ) / 4,
		FrameCenterX - ( s0 * 3 + c0 ) / 4, FrameCenterY + ( c0 * 3 - s0 ) / 4,
		_PMoyou );	/* 斜線上	*/
	line( FrameCenterX - ( s0 + c0 ) / 2, FrameCenterY + ( c0 - s0 ) / 2,
		FrameCenterX + ( s0 + c0 ) / 2, FrameCenterY - ( c0 - s0 ) / 2,
		_PMoyou );	/* 中縦線	*/
	line( FrameCenterX, FrameCenterY,
		FrameCenterX - s0 / 2, FrameCenterY + c0 / 2,
		_PMoyou );	/* 斜線下	*/

	if( object02_angle < 0.75 )
		line( FrameCenterX + ( c0 - s0 ) / 2, FrameCenterY + ( s0 + c0 ) / 2,
			FrameCenterX - ( c0 - s0 ) / 2, FrameCenterY - ( s0 + c0 ) / 2,
			_PMoyou );
}


/*-//-- 内枠 -----------------------------------------------------------*/
static float	object03_angle = startangle + objectstep;
void object031()
{												/* 内枠線				*/
	int			c0, s0;
	float		mag;
struct
	polytops	tops;

	mag  = 65 * ( object03_angle + startmag );

	c0 = (int)( cos( object03_angle * PI ) * mag );
	s0 = (int)( sin( object03_angle * PI ) * mag );

	tops.x[0] = FrameCenterX + c0;
	tops.x[1] = FrameCenterX - s0;
	tops.x[2] = FrameCenterX - c0;
	tops.x[3] = FrameCenterX + s0;
	tops.y[0] = FrameCenterY + s0;
	tops.y[1] = FrameCenterY + c0;
	tops.y[2] = FrameCenterY - s0;
	tops.y[3] = FrameCenterY - c0;
	boxfill( &tops, _PUchiwaku );				/* 内部塗りつぶし		*/

	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - c0, FrameCenterY - s0, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + c0, FrameCenterY + s0, _PWhite );
												/* 内枠線				*/

	if( object03_angle < 0.75 )
	{
		if( object03_angle > 0.5 )	object021f = 1;
		if( object03_angle > 0.25 )	object041f = 1;

		object03_angle += objectstep;
	}
}


/*-//-- 白角 -----------------------------------------------------------*/
static float	object04_angle = startangle + objectstep;
void object041()
{												/* 内枠線				*/
	int			c0, s0;
	float		mag;
struct
	polytops	tops;

	mag  = 56 * ( object04_angle + startmag );

	c0 = (int)( cos( object04_angle * PI ) * mag );
	s0 = (int)( sin( object04_angle * PI ) * mag );

	tops.x[0] = FrameCenterX + c0;
	tops.x[1] = FrameCenterX - s0;
	tops.x[2] = FrameCenterX - c0;
	tops.x[3] = FrameCenterX + s0;
	tops.y[0] = FrameCenterY + s0;
	tops.y[1] = FrameCenterY + c0;
	tops.y[2] = FrameCenterY - s0;
	tops.y[3] = FrameCenterY - c0;
	boxfill( &tops, _PShirokaku );				/* 内部塗りつぶし		*/

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX - s0, FrameCenterY + c0, _PWhite );
	line( FrameCenterX - s0, FrameCenterY + c0,
			FrameCenterX - c0, FrameCenterY - s0, _PWhite );
	line( FrameCenterX - c0, FrameCenterY - s0,
			FrameCenterX + s0, FrameCenterY - c0, _PWhite );
	line( FrameCenterX + s0, FrameCenterY - c0,
			FrameCenterX + c0, FrameCenterY + s0, _PWhite );
												/* 外枠					*/

	if( object04_angle < 0.75 )
		object04_angle += objectstep;
}


/*-//-- Ｈ字 -----------------------------------------------------------*/
static float	object05_angle = startangle + objectstep;
void object051()
{
	int		c0, s0, c3, s3;
	float	mag, mag3;

	mag  = 45 * ( object05_angle + startmag );
	mag3 = 64 * ( object05_angle + startmag );

	c0 = (int)( cos( ( object05_angle + 0.25 ) * PI ) * mag );
	s0 = (int)( sin( ( object05_angle + 0.25 ) * PI ) * mag );
	c3 = (int)( cos( object05_angle * PI ) * mag3 );
	s3 = (int)( sin( object05_angle * PI ) * mag3 );

	line( FrameCenterX + c0, FrameCenterY + s0,
			FrameCenterX - c0, FrameCenterY - s0    , _PLogo );
	line( FrameCenterX + c0, FrameCenterY + s0 + 1,
			FrameCenterX - c0, FrameCenterY - s0 + 1, _PLogo );
	line( FrameCenterX + c0, FrameCenterY + s0 - 1,
			FrameCenterX - c0, FrameCenterY - s0 - 1, _PLogo );
												/* 横棒					*/
	line( FrameCenterX + c3, FrameCenterY + s3,
			FrameCenterX - s3, FrameCenterY + c3    , _PLogo );
	line( FrameCenterX + c3 + 1, FrameCenterY + s3,
			FrameCenterX - s3 + 1, FrameCenterY + c3, _PLogo );
	line( FrameCenterX + c3 - 1, FrameCenterY + s3,
			FrameCenterX - s3 - 1, FrameCenterY + c3, _PLogo );
												/* 左縦棒				*/
	line( FrameCenterX - c3, FrameCenterY - s3,
			FrameCenterX + s3, FrameCenterY - c3    , _PLogo );
	line( FrameCenterX - c3 + 1, FrameCenterY - s3,
			FrameCenterX + s3 + 1, FrameCenterY - c3, _PLogo );
	line( FrameCenterX - c3 - 1, FrameCenterY - s3,
			FrameCenterX + s3 - 1, FrameCenterY - c3, _PLogo );
												/* 右縦棒				*/

	if( object05_angle < 0.75 )
		object05_angle += objectstep;
}


/*-//-- Ｏ字 -----------------------------------------------------------*/
static float	object06_angle = objectstep;
void object061()
{
	int		mag;

	mag  = (int)( 36 * object06_angle );

	circlethick( FrameCenterX, FrameCenterY, mag - 1, mag + 1, _PLogo );

	if( object06_angle < 1 )
		object06_angle += objectstep;
}


/*-//-- Ｓ字 -----------------------------------------------------------*/
static float	object07_angle = startangle + objectstep;
void object071()
{
	int		c0, s0;
	float	mag;

	mag = 34 * ( object07_angle + startmag );

	c0 = roundoff( cos( ( object07_angle + 0.75 ) * PI ) * mag );
	s0 = roundoff( sin( ( object07_angle + 0.75 ) * PI ) * mag );
	/* int キャストだとＳの中心が揺れるため roundoff を使用する			*/

	if( mag > 2 )
	{	/* 半径０での定義域違反回避										*/
		arcthick( FrameCenterX + c0, FrameCenterY + s0,
			( object07_angle - 0.25 ) * PI, ( object07_angle + 0.75 ) * PI,
			mag-1, mag+1, _PLogo );
		arcthick( FrameCenterX - c0, FrameCenterY - s0,
			( object07_angle + 0.75 ) * PI, ( object07_angle - 0.25 ) * PI,
			mag-1, mag+1, _PLogo );
	}

	if( object07_angle < 0.75 )
		object07_angle += objectstep;
}


/*----------------------------------------------------------------------*/
void drow_object()
{
	do
	{
		frameReset();
		object011();
		object012();
		object013();							/* 外枠					*/

		if( object021f == 1 )	object021();	/* 中枠塗り				*/
		if( object031f == 1 )	object031();	/* 内枠					*/
		if( object014f == 1 )	object014();	/* 外枠横線				*/
		if( object041f == 1 )	object041();	/* 内枠白				*/

		if( object021f == 1 )	object025();	/* 中枠模様				*/
		if( object031f == 1 )	object051();	/* Ｈ字					*/
		if( object041f == 1 )	object061();	/* Ｏ字					*/
		if( object021f == 1 )					/* 中枠					*/
		{
			object022();
			object023();
			object024();
			object071();						/* Ｓ字					*/
		}

	} while( !object_complete );
	set_viewplane( plane & 1 );
}


void drift_palette()
{
	float		f;
	int			i;

	for( f = 0 ; f <= 1 ; f += driftstep )
	{
		i = (int)( 40 * ( 1 - f ) );
		i += 20;
		SetPaletteM( _PSotowaku, i, i/4, i/4 );
												/* 外枠潰し → 黒		*/
		i = (int)( 15 * ( 1 - f ) ) + 15;
		SetPaletteM( _PNakawaku, 60, i, i );
												/* 中枠潰し → 赤		*/
		i = (int)( 24 * f );
		SetPaletteM( _PUchiwaku, 48+i/2, 48-i, 48-i );
												/* 内枠潰し → 暗赤		*/
		i = (int)( 30 * f );
		SetPaletteM( _PShirokaku, 54+i/5, 54-i, 54-i );
												/* 白角     → 暗赤		*/

		i = (int)( 60 * f );
		SetPaletteM( _PLogo, i, i/4, i/4 );
												/* HOS 文字 → 赤		*/
		i = (int)( 45 * f ) + 15;
		SetPaletteM( _PMoyou, i, i/2, i/2 );
												/* 模様     → 薄赤		*/
		i = (int)( 48 * f );
		SetPaletteM( _PSotoline, i/16+60, i + 15, i + 15 );
												/* 外枠縦線 → 白		*/
		ChangePalettesM();
	}
	for( f = 0 ; f <= 1 ; f += driftstep )
	{
		i = (int)( 20 * ( 1 - f ) );
		SetPaletteM( _PSotowaku, i, i/4, i/4 );
												/* 外枠潰し → 黒		*/
		i = (int)( 40 * ( 1 - f ) );
		i += 20;
		SetPaletteM( _PNakawaku, i, i/4, i/4 );
												/* 中枠潰し → 黒		*/

		i = (int)(  9 * ( 1 - f ) );
		SetPaletteM( _PUchiwaku, 60, i+15, i+15 );
												/* 内枠潰し → 赤		*/
		SetPaletteM( _PShirokaku, 60, i+15, i+15 );
												/* 白角     → 赤		*/
		i = (int)( 33 * f );
		SetPaletteM( _PMoyou, i/11+60, i+30, i+30 );
												/* 模様     → 白		*/
		ChangePalettesM();
	}
	for( f = 0 ; f <= 1 ; f += driftstep )
	{
		i = (int)( 20 * ( 1 - f ) );
		SetPaletteM( _PNakawaku, i, i/4, i/4 );
												/* 中枠潰し → 黒		*/
		i = (int)( 60 * ( 1 - f ) );
		SetPaletteM( _PUchiwaku, i, i/4, i/4 );
												/* 内枠潰し → 黒		*/
		SetPaletteM( _PShirokaku, i, i/4, i/4 );
												/* 白角     → 黒		*/
		ChangePalettesM();
	}
}


void print_copyright()
{
	putg( FrameCenterX - 96, FrameCenterY - 124, " Hyper Opera", _PLogo, 2 );
	putg( FrameCenterX +  1, FrameCenterY - 124, "ting System ", _PLogo, 2 );
	putg( FrameCenterX - 24, FrameCenterY - 108, "Ver",          _PLogo, 2 );
	putg( FrameCenterX +  1, FrameCenterY - 108, "1.0",          _PLogo, 2 );
	putg( FrameCenterX - 56, FrameCenterY -  92, "for ALL",      _PLogo, 2 );
	putg( FrameCenterX +  1, FrameCenterY -  92, " LABORS",      _PLogo, 2 );
	delayv( 4 );
	putg( FrameCenterX - 96, FrameCenterY +  94, "        (c) ", _PLogo, 2 );
	putg( FrameCenterX +  1, FrameCenterY +  94, "1999",         _PLogo, 2 );
	putg( FrameCenterX - 96, FrameCenterY + 110, "Shinohara He", _PLogo, 2 );
	putg( FrameCenterX +  1, FrameCenterY + 110, "avy Industry", _PLogo, 2 );
}


int enter_pass()
{
static
	char	passe[10] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };
	int		idx;
	int		counter;							/* 初期化不要			*/

	vramclear( _PBlack );

	/* 論理回路に接続せよ												*/
	putg( FrameCenterX - 84, FrameCenterY -  8, "attach cd 01 /", _PWhite, 1 );

	/* カーソル表示して入力待ち											*/
	keyclear();
	while( !getch6() )
	{
		put_font( FrameCenterX + 28, FrameCenterY - 8, 0x20, _PWhite, _PBlack );
		delayv( 8 );
		put_font( FrameCenterX + 28, FrameCenterY - 8, 0x20, _PBlack, _PWhite );
		delayv( 8 );
	}

	/* スクロールアップしてパスワードを入力せよ							*/
	putg( FrameCenterX - 84, FrameCenterY -  8, "              ",        _PBlack, 0 );
	putg( FrameCenterX - 84, FrameCenterY - 24, "attach cd 01 /",        _PWhite, 0 );
	putg( FrameCenterX - 84, FrameCenterY -  8, "enter author password", _PWhite, 1 );
	delayv( 30 );

	/* スクロールアップしてパス入力へ									*/
	putg( FrameCenterX - 84, FrameCenterY - 40,
		"attach cd 01 /",        _PWhite, 0 );
	putg( FrameCenterX - 84, FrameCenterY - 24,
		"enter author password", _PWhite, 0 );
	putg( FrameCenterX - 84, FrameCenterY -  8,
		"                     ", _PBlack, 0 );
	putg( FrameCenterX - 84, FrameCenterY -  8,
		"pass:",                 _PWhite, 1 );

	/* とりあえず入力待ち												*/
	idx = 0;
	keyclear();
	while( 1 )
	{
		if( !( counter & 15 ) )
			put_font( FrameCenterX - 44 + ( idx * 8 ), FrameCenterY - 8,
				0x20, _PWhite, _PBlack );
		else if( !( counter & 7 ) )
			put_font( FrameCenterX - 44 + ( idx * 8 ), FrameCenterY - 8,
				0x20, _PBlack, _PWhite );
		delayv( 1 );
		counter++;

		passe[idx] = getch6();
		if( passe[idx] )
		{
			if( iskanji( passe[idx] ) )			/* 2byte 文字 1byte 目	*/
				getch6();						/* 2byte 目を読み捨て	*/
			if( ( 0x20 <= passe[idx] ) && ( passe[idx] <= 0x7f ) && ( idx < 8 ) )
			{									/* ふつ～の文字の場合	*/
				put_font( FrameCenterX - 44 + ( idx * 8 ), FrameCenterY - 8, passe[idx], _PBlack, _PWhite );
				idx++;
			}

			if( passe[idx] == 13 )				/* Return				*/
				break;
			if( passe[idx] ==  8 )				/* BackSpace			*/
			{
				passe[idx] = NULL;				/* 入力を消し～の		*/
				put_font( FrameCenterX - 44 + ( idx * 8 ), FrameCenterY - 8, 0x20, _PBlack, _PWhite );
				if( idx > 0 )					/* １文字戻し～の		*/
					idx--;
			}
		}
	}
	put_font( FrameCenterX - 44 + ( idx * 8 ), FrameCenterY - 8, 0x20, _PBlack, _PWhite );

	passe[idx] = NULL;
	return( !strcmp( passe, "E.HOBA" ) );		/* 例の pass か？		*/
}


void hangup()
{
	vramclear( _PBlack );
	delayv( 60 );
	putg( FrameCenterX - 144, FrameCenterY - 40,
		" Go to, let us go down, and there confound",   _PWhite, 2 );
	delayv( 30 );
	putg( FrameCenterX - 144, FrameCenterY - 24,
		"their language, that they may not understand", _PWhite, 2 );
	delayv( 30 );
	putg( FrameCenterX - 144, FrameCenterY -  8,
		"one another's speech.",                        _PWhite, 2 );

	while( 1 );									/* 無限るーぷ (笑		*/
}


/*----------------------------------------------------------------------*/
void main( int argc, char* argv[] )
{
	int		vmode;
	int		i;
	int		opuse, pass, wait;

	opuse = pass = wait = 0;
	for( i = 1 ; i < argc ; i++ )
	{
		switch( argv[i][1] )
		{
			case 'b' :
			case 'B' :							/* 青系統使用			*/
				type0 = 1;
				break;

			case 'k' :
			case 'K' :							/* 終了後のキー待ち		*/
				if( argv[i][2] == '1' )
					opuse = 1;					/* 待たない				*/
				else if( argv[i][2] == '2' )
					opuse = 2;					/* 画面復帰もなし		*/
				break;

			case 'p' :
			case 'P' :							/* パスワード使用		*/
				pass = 1;
				break;

			case 'w' :
			case 'W' :							/* デモ開始待ちアリ		*/
				wait = 1;
				break;
		}
	}

	vmode = get_videomode();
	modechange( 0x101 );						/* 画面モード変更		*/
	vramclear( _PBlack );

	if( wait )
	{
		set_viewplane( 0 );
		set_rwplane( 0 );
		set_pal( _PWhite, 63, 63, 63 );			/* 98でも00でも同じ色	*/
		put_string( FrameCenterX - 92, FrameCenterY - 8,
							"Hit space key to start.", -1, _PWhite );
		inkeywait();
	}

	SetPaletteM( _PBlack,     0,   0,   0 );
	SetPaletteM( _PWhite,     63,  63,  63 );
	SetPaletteM( _PSotowaku,  60,  15,  15 );	/* 外枠潰し				*/
	SetPaletteM( _PNakawaku,  60,  30,  30 );	/* 中枠潰し				*/
	SetPaletteM( _PUchiwaku,  48,  48,  48 );	/* 内枠潰し				*/
	SetPaletteM( _PShirokaku, 54,  54,  54 );	/* 白角					*/
	SetPaletteM( _PLogo,       0,   0,   0 );	/* HOS 文字				*/
	SetPaletteM( _PMoyou,     15,  15,  15 );	/* 模様					*/
	SetPaletteM( _PSotoline,  60,  15,  15 );	/* 外枠縦線				*/
	ChangePalettesM();

	drow_object();								/* 図形描き～の			*/
	delayv( 20 );
	drift_palette();							/* 色を滑らせ～の		*/
	delayv( 30 );
	print_copyright();							/* こぴーを書き～の		*/

	switch( opuse )
	{
		case 1:									/* 画面復帰して終わり	*/
			set_videomode( vmode );
			break;

		case 2:									/* 全部省略				*/
			break;

		default:
			inkeywait();
			if( pass )
			{
				if( enter_pass() )				/* んでもってパス		*/
					hangup();
			}
			set_videomode( vmode );				/* 画面モード復帰		*/
	}
}
