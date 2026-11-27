#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "portable.h"
#include "is31fl3731.h"
#include "timers.h"
#include "fonts/anims.h"

#include "display.h"

// 17x7 score display. everything here runs from the main loop on DISPLAY_TMR,
// like the old display-server.py did in its own process on the pi zero:
//   - text is centered, or scrolls when it's wider than the display
//   - new text flashes full brightness and fades down over a second
//   - the ball number comes with a rolling ball
//   - attract mode cycles messages, the last score and the animations

#define DISPLAY_W         17
#define DISPLAY_H          7
#define TICK_MS           20
#define SCROLL_MS         60    // per pixel
#define FADE_MS         1000
#define BALL_MS           70    // 14 frames a second, like display-server.py
#define MESSAGE_MS      1500    // a message that fits holds this long
#define ATTRACT_SCORE_MS 4000
#define LEVEL_FULL       255
#define LEVEL_BASE       140    // normal brightness, about what the old 0.3 linear scale gave

//////////////////////////////////////////////////////////////////////////
// fonts, d3 is the big one, small is 3x5 for scores that don't fit in d3

typedef struct __attribute__((packed)) {
  uint8_t ascii;
  uint8_t width;
  uint8_t height;
  uint8_t data[];
} font_t;

static const uint8_t font_d3[] = {
  #include "fonts/d3.txt"
};
static const uint8_t font_small[] = {
  #include "fonts/small.txt"
};

typedef enum { FONT_D3, FONT_SMALL } fontId;

static const font_t *findIn( char ch, const uint8_t *font, int font_sz ) {
  const uint8_t *p = font;
  while ( p < font + font_sz ) {
    const font_t *f = (const font_t*)p;
    if ( f->ascii == ch ) {
      return f;
    }
    p += sizeof(font_t) + (f->width * f->height);
  }
  return NULL;
}

// d3 is letters and digits only, borrow anything else (space, !) from small
static const font_t *findChar( char ch, fontId font ) {
  const font_t *f = NULL;
  if ( font == FONT_D3 ) {
    f = findIn( ch, font_d3, sizeof(font_d3) );
  }
  if ( !f ) {
    f = findIn( ch, font_small, sizeof(font_small) );
  }
  return f;
}

static int textWidth( const char *text, fontId font ) {
  int width = 0;
  for ( ; *text; text++ ) {
    const font_t *f = findChar( *text, font );
    width += ( f ? f->width : 0 ) + 1;
  }
  return width ? width - 1 : 0; // no gap after the last char
}

//////////////////////////////////////////////////////////////////////////
// drawing, a shadow canvas so the desktop sim can print it

static uint8_t canvas[ DISPLAY_H ][ DISPLAY_W ];

static void clear(void) {
  memset( canvas, 0x00, sizeof(canvas) );
  is31fl3731Clear();
}

static void pixel( int x, int y, uint8_t v ) {
  if ( x < 0 || x >= DISPLAY_W || y < 0 || y >= DISPLAY_H ) return;
  canvas[y][x] = v;
  is31fl3731DrawPixel( x, y, v );
}

static void drawText( const char *text, fontId font, int x0, int y0 ) {
  for ( ; *text; text++ ) {
    const font_t *f = findChar( *text, font );
    if ( !f ) continue;
    for (int x=0; x<f->width; x++) {
      for (int y=0; y<f->height; y++) {
        uint8_t v = f->data[ (y*f->width) + x ];
        if ( v ) pixel( x0+x, y0+y, v );
      }
    }
    x0 += f->width + 1;
  }
}

static void drawBitmap( const uint8_t *px, int w, int h, int x0, int y0 ) {
  for (int y=0; y<h; y++) {
    for (int x=0; x<w; x++) {
      uint8_t v = px[ y*w + x ];
      if ( v ) pixel( x0+x, y0+y, v );
    }
  }
}

#if !defined( RASPBERRY ) && !defined( RASPBERRY_PICO )
// desktop sim: STEWIE_DISPLAY=1 prints each new picture
static void simPrint(void) {
  static int enabled = -1;
  if ( enabled < 0 ) enabled = getenv( "STEWIE_DISPLAY" ) != NULL;
  if ( !enabled ) return;
  printf("display +-----------------+\n");
  for (int y=0; y<DISPLAY_H; y++) {
    printf("display |");
    for (int x=0; x<DISPLAY_W; x++) {
      uint8_t v = canvas[y][x];
      putchar( v > 0xc0 ? '#' : v > 0x80 ? '+' : v > 0x30 ? ':' : v ? '.' : ' ' );
    }
    printf("|\n");
  }
  printf("display +-----------------+\n");
}
#else
#define simPrint() do {} while(0)
#endif

//////////////////////////////////////////////////////////////////////////
// animations

typedef struct {
  const char *name;
  int frames;
  const uint8_t *px;     // frames * ANIM_H * ANIM_W
  const uint16_t *ms;
} anim_t;

#define ANIM(n) { #n, sizeof(anim_##n##_ms)/sizeof(anim_##n##_ms[0]), &anim_##n##_px[0][0][0], anim_##n##_ms }
static const anim_t anims[ ANIM_QTY ] = {
  [ANIM_STEWIE] = ANIM(stewie),
  [ANIM_GUN]    = ANIM(gun),
  [ANIM_GUN2]   = ANIM(gun2),
  [ANIM_RAYGUN] = ANIM(raygun),
  [ANIM_MONKEY] = ANIM(monkey),
};

//////////////////////////////////////////////////////////////////////////
// what's on the display

typedef enum { SHOW_BLANK, SHOW_TEXT, SHOW_ANIM, SHOW_BALL } show_t;

typedef struct {
  show_t what;
  bool temporary;        // a message or animation, goes back to the score/attract after
  bool flash;            // starts full brightness and fades to normal
  // text
  char text[40];
  fontId font;
  int width;
  bool scroll;           // wider than the display
  int passes;            // scroll passes before it's done, 0 = forever
  uint32_t holdMs;       // static text: done after this, 0 = forever
  // animation
  animId anim;
  int loops;             // 0 = forever
  // ball
  int ball;
} item_t;

static item_t cur;
static uint32_t started;      // ms when cur went up
static uint32_t stepAt;       // ms of the next scroll/frame step
static int scrollX;
static int frame;
static bool dirty;

static bool attract = false;
static int attractStep = 0;
static uint32_t lastScore = 0;
static bool haveScore = false; // a game has been played

static void next(void);

static void show( const item_t *item ) {
  cur = *item;
  started = getSysTime();
  frame = 0;
  switch ( cur.what ) {
    case SHOW_ANIM: stepAt = started + anims[ cur.anim ].ms[0]; break;
    case SHOW_BALL: stepAt = started + BALL_MS; break;
    default:        stepAt = started + SCROLL_MS; break;
  }
  scrollX = cur.scroll ? DISPLAY_W : (DISPLAY_W - cur.width) / 2;
  dirty = true;
}

static void textItem( item_t *item, const char *text, fontId font ) {
  memset( item, 0x00, sizeof(*item) );
  item->what = SHOW_TEXT;
  item->flash = true;
  snprintf( item->text, sizeof(item->text), "%s", text );
  item->font = font;
  item->width = textWidth( item->text, font );
  item->scroll = item->width > DISPLAY_W;
}

// big font if it fits, then small, then scroll the big one
static void scoreItem( item_t *item, uint32_t score ) {
  char s[12];
  snprintf( s, sizeof(s), "%u", (unsigned)score );
  textItem( item, s, FONT_D3 );
  if ( item->scroll ) {
    textItem( item, s, FONT_SMALL );
    if ( item->scroll ) {
      textItem( item, s, FONT_D3 );
    }
  }
}

static void render(void) {
  clear();
  switch ( cur.what ) {
    case SHOW_TEXT:
      drawText( cur.text, cur.font, scrollX, 1 );
      break;
    case SHOW_ANIM: {
      const anim_t *a = &anims[ cur.anim ];
      drawBitmap( a->px + frame * ANIM_W * ANIM_H, ANIM_W, ANIM_H, 0, 0 );
      break; }
    case SHOW_BALL: {
      drawBitmap( &ball_px[ frame % 7 ][0][0], BALL_W, BALL_H, 1, 0 );
      char s[4];
      snprintf( s, sizeof(s), "%d", cur.ball );
      drawText( s, FONT_D3, 10, 1 );
      break; }
    case SHOW_BLANK:
    default:
      break;
  }
  simPrint();
}

static void displayTimer( timerEvent id, uint16_t data ) {
  uint32_t now = getSysTime();
  uint32_t elapsed = now - started;

  switch ( cur.what ) {
    case SHOW_TEXT:
      if ( cur.scroll ) {
        if ( (int32_t)(now - stepAt) >= 0 ) {
          stepAt = now + SCROLL_MS;
          scrollX--;
          dirty = true;
          if ( scrollX < -cur.width ) {
            if ( cur.passes == 1 ) { next(); return; }
            if ( cur.passes > 1 ) cur.passes--;
            scrollX = DISPLAY_W;
          }
        }
      } else if ( cur.holdMs && elapsed >= cur.holdMs ) {
        next();
        return;
      }
      break;

    case SHOW_ANIM:
      if ( (int32_t)(now - stepAt) >= 0 ) {
        const anim_t *a = &anims[ cur.anim ];
        frame++;
        if ( frame >= a->frames ) {
          frame = 0;
          if ( cur.loops == 1 ) { next(); return; }
          if ( cur.loops > 1 ) cur.loops--;
        }
        stepAt = now + a->ms[ frame ];
        dirty = true;
      }
      break;

    case SHOW_BALL:
      if ( (int32_t)(now - stepAt) >= 0 ) {
        stepAt = now + BALL_MS;
        frame++;
        dirty = true;
      }
      break;

    default:
      break;
  }

  // fade from full down to normal after something new goes up
  bool fading = cur.flash && elapsed < FADE_MS;
  uint8_t level = fading ? LEVEL_FULL - ( (LEVEL_FULL - LEVEL_BASE) * elapsed ) / FADE_MS : LEVEL_BASE;
  static bool wasFading = false;

  if ( dirty ) {
    render();
  }
  if ( dirty || fading || wasFading ) {
    is31fl3731Show( level );
  }
  wasFading = fading;
  dirty = false;
}

//////////////////////////////////////////////////////////////////////////
// attract mode

static void attractNext(void) {
  item_t item;
  for (;;) {
    int step = attractStep++;
    switch ( step ) {
      case 0:
        if ( !haveScore ) continue;
        scoreItem( &item, lastScore );
        if ( !item.scroll ) item.holdMs = ATTRACT_SCORE_MS;
        item.passes = 2;
        break;
      case 1:
        textItem( &item, "VICTORY SHALL BE MINE!", FONT_D3 );
        item.passes = 1;
        break;
      case 2:
        memset( &item, 0, sizeof(item) );
        item.what = SHOW_ANIM; item.anim = ANIM_STEWIE; item.loops = 2;
        break;
      case 3:
        memset( &item, 0, sizeof(item) );
        item.what = SHOW_ANIM; item.anim = ANIM_GUN; item.loops = 2;
        break;
      case 4:
        memset( &item, 0, sizeof(item) );
        item.what = SHOW_ANIM; item.anim = ANIM_GUN2; item.loops = 1;
        break;
      case 5:
        textItem( &item, "Press Start", FONT_D3 );
        item.passes = 1;
        break;
      case 6:
        memset( &item, 0, sizeof(item) );
        item.what = SHOW_ANIM; item.anim = ANIM_MONKEY; item.loops = 2;
        break;
      case 7:
        memset( &item, 0, sizeof(item) );
        item.what = SHOW_ANIM; item.anim = ANIM_RAYGUN; item.loops = 2;
        break;
      default:
        attractStep = 0;
        continue;
    }
    show( &item );
    return;
  }
}

// cur is done, what's next
static void next(void) {
  if ( attract ) {
    attractNext();
  } else {
    item_t item;
    scoreItem( &item, lastScore );
    item.flash = false;
    show( &item );
  }
}

//////////////////////////////////////////////////////////////////////////
// api

// set to 1 to check the panel at boot: one full brightness column walks left
// to right, then one row top to bottom. any other led that lights is a ghost.
#define DISPLAY_TEST 0

static void displayTest(void) {
  for (int x=0; x<DISPLAY_W; x++) {
    clear();
    for (int y=0; y<DISPLAY_H; y++) pixel( x, y, 0xff );
    is31fl3731Show( LEVEL_FULL );
    usleep( 400 * 1000 );
  }
  for (int y=0; y<DISPLAY_H; y++) {
    clear();
    for (int x=0; x<DISPLAY_W; x++) pixel( x, y, 0xff );
    is31fl3731Show( LEVEL_FULL );
    usleep( 400 * 1000 );
  }
  clear();
  is31fl3731Show( 0 );
}

void displayInit(void) {
  printf("displayInit()\n");
  is31fl3731Init();
  if ( DISPLAY_TEST ) {
    displayTest();
  }
  memset( &cur, 0x00, sizeof(cur) );
  initTimer( DISPLAY_TMR, displayTimer );
  setTimer( DISPLAY_TMR, TICK_MS, 0 );
}

void displayText(char *text) {
  printf("display: %s\n", text);
  item_t item;
  textItem( &item, text, FONT_D3 );
  show( &item );
}

void displayScore(int score) {
  lastScore = score;
  if ( cur.temporary ) {
    return; // shows when the message or animation finishes
  }
  printf("display: score %d\n", score);
  item_t item;
  scoreItem( &item, score );
  show( &item );
}

void displayBall(int ball) {
  printf("display: ball %d\n", ball);
  attract = false;
  haveScore = true;
  item_t item;
  memset( &item, 0x00, sizeof(item) );
  item.what = SHOW_BALL;
  item.flash = true;
  item.ball = ball;
  show( &item );
}

void displayMessage(const char *text) {
  printf("display: message %s\n", text);
  item_t item;
  textItem( &item, text, FONT_D3 );
  item.temporary = true;
  item.passes = 1;
  item.holdMs = MESSAGE_MS;
  show( &item );
}

void displayAnimation(animId anim, int loops) {
  if ( anim >= ANIM_QTY ) return;
  printf("display: animation %s\n", anims[anim].name);
  item_t item;
  memset( &item, 0x00, sizeof(item) );
  item.what = SHOW_ANIM;
  item.temporary = true;
  item.anim = anim;
  item.loops = loops > 0 ? loops : 1;
  show( &item );
}

void displayAttract(const char *intro) {
  printf("display: attract\n");
  attract = true;
  attractStep = 0;
  if ( intro ) {
    displayMessage( intro ); // then the attract cycle, starting with the final score
  } else {
    attractNext();
  }
}
