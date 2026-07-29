#include <Arduino.h>
#include <U8g2lib.h>
#include <Wire.h>

// ============================================================
// KONFIGURACE DISPLEJU - 2x SH1106 1.3" 128x64
// ============================================================
// Displej 1 (hra): hardwarove I2C na D1(SCL)/D2(SDA)
U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R0, /* reset=*/ U8X8_PIN_NONE);

// Druhy displej odstranen (zpusoboval sekani)

// ============================================================
// KONFIGURACE PINU
// ============================================================
#define ENC1_CLK   D5   // GPIO14
#define ENC1_DT    D6   // GPIO12
#define BUTTON_PIN D4   // GPIO2

// ============================================================
// HERNI KONSTANTY
// ============================================================
#define SCREEN_W     128
#define SCREEN_H     64
#define SCORE_AREA_H 10
#define PLAY_AREA_H  (SCREEN_H - SCORE_AREA_H)

#define PADDLE_W     3
#define PADDLE_H     16
#define PADDLE_MARGIN 2

#define BALL_SIZE    3
#define PADDLE_SPEED 3
#define BALL_SPEED_INIT 1.5f

#define WIN_SCORE    11

#define GAME_FPS     30
#define FRAME_TIME   (1000 / GAME_FPS)

#define LONG_PRESS_MS 800

// ============================================================
// OBTIZNOSTI BOTA
// ============================================================
enum Difficulty { DIFF_EASY, DIFF_MEDIUM, DIFF_HARD, DIFF_COUNT };

struct BotConfig {
  float speed;
  float reaction;
  float error;
  const char* name;
};

const BotConfig botConfigs[DIFF_COUNT] = {
  { 0.8f,  0.35f, 12.0f, "Easy"   },
  { 1.4f,  0.55f,  7.0f, "Medium" },
  { 2.2f,  0.80f,  3.0f, "Hard"   },
};

Difficulty currentDifficulty = DIFF_MEDIUM;

// ============================================================
// HERNI STAVY
// ============================================================
enum GameState {
  STATE_MENU,
  STATE_PLAYING,
  STATE_SCORED,
  STATE_GAME_OVER
};

// ============================================================
// HERNI PROMENNE
// ============================================================
GameState gameState = STATE_MENU;

float paddle1Y, paddle2Y;
float ballX, ballY;
float ballDX, ballDY;
float ballSpeed;

int score1 = 0;
int score2 = 0;

// Enkoder
volatile int enc1Steps = 0;
int enc1LastCLK;

// Bot
float botTargetY;
float botError;

// Tlacitko
unsigned long btnPressStart = 0;
bool btnWasPressed = false;
#define DEBOUNCE_MS 200

// Menu
int menuSelection = 1;

// Statistiky
int gamesWon = 0;
int gamesLost = 0;
int totalRallies = 0;     // pocet odrazu za hru
int longestRally = 0;     // nejdelsi rally za hru
int currentRally = 0;     // aktualni rally
int bestRallyEver = 0;    // nejdelsi rally celkove
unsigned long gameStartTime = 0;

// Casovace
unsigned long scoredTime = 0;
#define SCORED_PAUSE_MS 1500
unsigned long lastFrameTime = 0;

// ============================================================
// ENKODER - INTERRUPT
// ============================================================

IRAM_ATTR void enc1ISR() {
  int clk = digitalRead(ENC1_CLK);
  int dt = digitalRead(ENC1_DT);
  if (clk == LOW) {
    if (dt != clk) enc1Steps++;
    else enc1Steps--;
  }
}

int getEncoderSteps() {
  noInterrupts();
  int steps = enc1Steps;
  enc1Steps = 0;
  interrupts();
  return steps;
}

// ============================================================
// TLACITKO
// ============================================================

enum ButtonEvent { BTN_NONE, BTN_SHORT, BTN_LONG };

ButtonEvent readButtonEvent() {
  bool pressed = (digitalRead(BUTTON_PIN) == LOW);
  unsigned long now = millis();

  if (pressed && !btnWasPressed) {
    btnWasPressed = true;
    btnPressStart = now;
    return BTN_NONE;
  }
  if (pressed && btnWasPressed) {
    if (now - btnPressStart >= LONG_PRESS_MS) {
      btnWasPressed = false;
      btnPressStart = now;
      return BTN_LONG;
    }
    return BTN_NONE;
  }
  if (!pressed && btnWasPressed) {
    btnWasPressed = false;
    unsigned long duration = now - btnPressStart;
    if (duration >= DEBOUNCE_MS && duration < LONG_PRESS_MS) {
      return BTN_SHORT;
    }
    return BTN_NONE;
  }
  return BTN_NONE;
}

// ============================================================
// HERNI FUNKCE
// ============================================================

void resetBall(int directionToLoser) {
  ballX = SCREEN_W / 2.0f - BALL_SIZE / 2.0f;
  ballY = SCORE_AREA_H + PLAY_AREA_H / 2.0f - BALL_SIZE / 2.0f;
  ballSpeed = BALL_SPEED_INIT;

  float angle = (random(-30, 31)) * PI / 180.0f;
  ballDX = ballSpeed * cos(angle) * directionToLoser;
  ballDY = ballSpeed * sin(angle);

  const BotConfig& bot = botConfigs[currentDifficulty];
  botError = random(-bot.error * 10, bot.error * 10) / 10.0f;

  // Rally reset
  if (currentRally > longestRally) longestRally = currentRally;
  if (currentRally > bestRallyEver) bestRallyEver = currentRally;
  currentRally = 0;
}

void resetPaddles() {
  float center = SCORE_AREA_H + PLAY_AREA_H / 2.0f;
  paddle1Y = center - PADDLE_H / 2.0f;
  paddle2Y = center - PADDLE_H / 2.0f;
  botTargetY = paddle2Y;
  botError = 0;
}

void startNewGame() {
  score1 = 0;
  score2 = 0;
  totalRallies = 0;
  longestRally = 0;
  currentRally = 0;
  gameStartTime = millis();
  resetPaddles();
  resetBall(random(0, 2) == 0 ? -1 : 1);
  gameState = STATE_PLAYING;
}

void goToMenu() {
  gameState = STATE_MENU;
  menuSelection = (int)currentDifficulty;
  getEncoderSteps();
}

// ============================================================
// BOT
// ============================================================

void updateBot() {
  const BotConfig& bot = botConfigs[currentDifficulty];

  float ballCenterY = ballY + BALL_SIZE / 2.0f;
  float paddleCenterY = paddle2Y + PADDLE_H / 2.0f;

  if (ballDX > 0) {
    botTargetY = ballCenterY + botError;
  } else {
    float center = SCORE_AREA_H + PLAY_AREA_H / 2.0f;
    botTargetY = center + botError;
  }

  float diff = botTargetY - paddleCenterY;
  float move = diff * bot.reaction;
  if (move > bot.speed) move = bot.speed;
  if (move < -bot.speed) move = -bot.speed;

  paddle2Y += move;
  if (paddle2Y < SCORE_AREA_H) paddle2Y = SCORE_AREA_H;
  if (paddle2Y + PADDLE_H > SCREEN_H) paddle2Y = SCREEN_H - PADDLE_H;
}

// ============================================================
// MICEK
// ============================================================

void updateBall() {
  const BotConfig& bot = botConfigs[currentDifficulty];

  ballX += ballDX;
  ballY += ballDY;

  if (ballY <= SCORE_AREA_H) {
    ballY = SCORE_AREA_H;
    ballDY = -ballDY;
  }
  if (ballY + BALL_SIZE >= SCREEN_H) {
    ballY = SCREEN_H - BALL_SIZE;
    ballDY = -ballDY;
  }

  // Levy paddle (Hrac)
  float p1Right = PADDLE_MARGIN + PADDLE_W;
  if (ballDX < 0 &&
      ballX <= p1Right &&
      ballX + BALL_SIZE >= PADDLE_MARGIN &&
      ballY + BALL_SIZE >= paddle1Y &&
      ballY <= paddle1Y + PADDLE_H) {

    float hitPos = (ballY + BALL_SIZE / 2.0f - paddle1Y) / PADDLE_H;
    float angle = (hitPos - 0.5f) * 2.0f * 60.0f * PI / 180.0f;

    ballSpeed += 0.1f;
    if (ballSpeed > 4.0f) ballSpeed = 4.0f;

    ballDX = ballSpeed * cos(angle);
    ballDY = ballSpeed * sin(angle);
    ballX = p1Right;

    currentRally++;
    totalRallies++;
    botError = random(-bot.error * 10, bot.error * 10) / 10.0f;
  }

  // Pravy paddle (Bot)
  float p2Left = SCREEN_W - PADDLE_MARGIN - PADDLE_W;
  if (ballDX > 0 &&
      ballX + BALL_SIZE >= p2Left &&
      ballX <= SCREEN_W - PADDLE_MARGIN &&
      ballY + BALL_SIZE >= paddle2Y &&
      ballY <= paddle2Y + PADDLE_H) {

    float hitPos = (ballY + BALL_SIZE / 2.0f - paddle2Y) / PADDLE_H;
    float angle = (hitPos - 0.5f) * 2.0f * 60.0f * PI / 180.0f;

    ballSpeed += 0.1f;
    if (ballSpeed > 4.0f) ballSpeed = 4.0f;

    ballDX = -ballSpeed * cos(angle);
    ballDY = ballSpeed * sin(angle);
    ballX = p2Left - BALL_SIZE;

    currentRally++;
    totalRallies++;
  }

  // Body
  if (ballX + BALL_SIZE < 0) {
    score2++;
    scoredTime = millis();
    gameState = (score2 >= WIN_SCORE) ? STATE_GAME_OVER : STATE_SCORED;
    if (gameState == STATE_SCORED) resetBall(-1);
    if (gameState == STATE_GAME_OVER) {
      gamesLost++;
      if (currentRally > longestRally) longestRally = currentRally;
      if (currentRally > bestRallyEver) bestRallyEver = currentRally;
    }
  }
  if (ballX > SCREEN_W) {
    score1++;
    scoredTime = millis();
    gameState = (score1 >= WIN_SCORE) ? STATE_GAME_OVER : STATE_SCORED;
    if (gameState == STATE_SCORED) resetBall(1);
    if (gameState == STATE_GAME_OVER) {
      gamesWon++;
      if (currentRally > longestRally) longestRally = currentRally;
      if (currentRally > bestRallyEver) bestRallyEver = currentRally;
    }
  }
}

// ============================================================
// VYKRESLENI - DISPLEJ 1 (HRA)
// ============================================================

void drawScore() {
  display.setFont(u8g2_font_5x7_tr);
  display.drawStr(1, 8, botConfigs[currentDifficulty].name);

  char buf[16];
  snprintf(buf, sizeof(buf), "%d:%d", score1, score2);
  display.setFont(u8g2_font_6x10_tr);
  int w = display.getStrWidth(buf);
  display.drawStr((SCREEN_W - w) / 2, 9, buf);

  int bars = (int)((ballSpeed - BALL_SPEED_INIT) / (4.0f - BALL_SPEED_INIT) * 4);
  if (bars < 0) bars = 0;
  if (bars > 4) bars = 4;
  for (int i = 0; i < bars; i++) {
    display.drawBox(SCREEN_W - 3 - i * 4, 8 - (i + 1) * 2, 3, (i + 1) * 2);
  }

  display.drawHLine(0, SCORE_AREA_H, SCREEN_W);
}

void drawField() {
  for (int y = SCORE_AREA_H + 2; y < SCREEN_H; y += 4) {
    display.drawPixel(SCREEN_W / 2, y);
  }
}

void drawPaddles() {
  display.drawBox(PADDLE_MARGIN, (int)paddle1Y, PADDLE_W, PADDLE_H);
  display.drawBox(SCREEN_W - PADDLE_MARGIN - PADDLE_W, (int)paddle2Y, PADDLE_W, PADDLE_H);
}

void drawBall() {
  display.drawBox((int)ballX, (int)ballY, BALL_SIZE, BALL_SIZE);
}

void drawMenu() {
  display.setFont(u8g2_font_7x14B_tr);
  const char* title = "PONG";
  int tw = display.getStrWidth(title);
  display.drawStr((SCREEN_W - tw) / 2, 14, title);

  display.drawHLine(20, 17, SCREEN_W - 40);

  display.setFont(u8g2_font_6x10_tr);
  const char* labels[DIFF_COUNT] = { "Easy", "Medium", "Hard" };
  int startY = 30;

  for (int i = 0; i < DIFF_COUNT; i++) {
    int y = startY + i * 12;
    int lw = display.getStrWidth(labels[i]);

    if (i == menuSelection) {
      int boxX = (SCREEN_W - lw) / 2 - 4;
      display.drawBox(boxX, y - 9, lw + 8, 11);
      display.setDrawColor(0);
      display.drawStr((SCREEN_W - lw) / 2, y, labels[i]);
      display.setDrawColor(1);
    } else {
      display.drawStr((SCREEN_W - lw) / 2, y, labels[i]);
    }
  }

  display.setFont(u8g2_font_5x7_tr);
  const char* hint = "Rotate=select Click=play";
  int hw = display.getStrWidth(hint);
  display.drawStr((SCREEN_W - hw) / 2, 63, hint);
}

void drawGameOverScreen() {
  display.setFont(u8g2_font_6x10_tr);
  const char* go = "GAME OVER";
  int gow = display.getStrWidth(go);
  display.drawStr((SCREEN_W - gow) / 2, 18, go);

  char buf[32];
  snprintf(buf, sizeof(buf), "%d : %d", score1, score2);
  display.setFont(u8g2_font_7x14B_tr);
  int bw = display.getStrWidth(buf);
  display.drawStr((SCREEN_W - bw) / 2, 36, buf);

  display.setFont(u8g2_font_6x10_tr);
  const char* winner = (score1 >= WIN_SCORE) ? "You win!" : "Bot wins!";
  int ww = display.getStrWidth(winner);
  display.drawStr((SCREEN_W - ww) / 2, 50, winner);

  display.setFont(u8g2_font_5x8_tr);
  const char* restart = "Click=again Hold=menu";
  int rw = display.getStrWidth(restart);
  display.drawStr((SCREEN_W - rw) / 2, 62, restart);
}

// ============================================================
// VYKRESLENI - DISPLEJ 2 (STATISTIKY)
// ============================================================


// ============================================================
// SETUP
// ============================================================

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ESP PONG vs BOT ===");

  pinMode(ENC1_CLK, INPUT);
  pinMode(ENC1_DT, INPUT);
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  enc1LastCLK = digitalRead(ENC1_CLK);
  attachInterrupt(digitalPinToInterrupt(ENC1_CLK), enc1ISR, FALLING);

  display.begin();
  display.setContrast(255);

  randomSeed(micros());
  resetPaddles();
  resetBall(1);

  gameState = STATE_MENU;
  lastFrameTime = millis();
}

// ============================================================
// HLAVNI SMYCKA
// ============================================================

void loop() {
  unsigned long now = millis();
  if (now - lastFrameTime < FRAME_TIME) return;
  lastFrameTime = now;

  int encSteps = getEncoderSteps();
  ButtonEvent btn = readButtonEvent();

  switch (gameState) {
    case STATE_MENU:
      menuSelection += encSteps;
      if (menuSelection < 0) menuSelection = 0;
      if (menuSelection >= DIFF_COUNT) menuSelection = DIFF_COUNT - 1;
      if (btn == BTN_SHORT) {
        currentDifficulty = (Difficulty)menuSelection;
        startNewGame();
      }
      break;

    case STATE_PLAYING:
      paddle1Y += encSteps * PADDLE_SPEED;
      if (paddle1Y < SCORE_AREA_H) paddle1Y = SCORE_AREA_H;
      if (paddle1Y + PADDLE_H > SCREEN_H) paddle1Y = SCREEN_H - PADDLE_H;
      updateBot();
      updateBall();
      if (btn == BTN_LONG) goToMenu();
      break;

    case STATE_SCORED:
      paddle1Y += encSteps * PADDLE_SPEED;
      if (paddle1Y < SCORE_AREA_H) paddle1Y = SCORE_AREA_H;
      if (paddle1Y + PADDLE_H > SCREEN_H) paddle1Y = SCREEN_H - PADDLE_H;
      if (now - scoredTime > SCORED_PAUSE_MS) gameState = STATE_PLAYING;
      if (btn == BTN_LONG) goToMenu();
      break;

    case STATE_GAME_OVER:
      if (btn == BTN_SHORT) startNewGame();
      if (btn == BTN_LONG) goToMenu();
      break;
  }

  // ---- VYKRESLENI ----
  display.clearBuffer();
  switch (gameState) {
    case STATE_MENU:
      drawMenu();
      break;
    case STATE_PLAYING:
    case STATE_SCORED:
      drawScore();
      drawField();
      drawPaddles();
      if (gameState == STATE_PLAYING) {
        drawBall();
      } else {
        if ((now / 200) % 2 == 0) drawBall();
      }
      break;
    case STATE_GAME_OVER:
      drawGameOverScreen();
      break;
  }
  display.sendBuffer();
}
