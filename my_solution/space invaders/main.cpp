#include "lib/leetlib.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include "lib/fmod/api/inc/fmod.h"

#define MAX_LEN 8

// --- ENUMS ---
enum GameState { STATE_MENU, STATE_NAME_ENTRY, STATE_PLAY, STATE_GAMEOVER, STATE_PAUSE, STATE_INSTRUCTIONS };
enum ExplosionType { EXPLOSION_ENEMY, EXPLOSION_PLAYER };

// --- FILE PATHS ---
const char* MUSIC_MENU = "music/bp_menu.wav";
const char* MUSIC_GAMEOVER = "music/bp_gameover.wav";
const char* MUSIC_INGAME[] = { "music/bp_loop01.wav", "music/bp_loop02.wav", "music/bp_loop03.wav" };
const int NUM_INGAME_LOOPS = sizeof(MUSIC_INGAME) / sizeof(MUSIC_INGAME[0]);

// --- CONSTANTS ---
const int ENEMY_ROWS = 5, ENEMY_COLS = 10, ENEMY_COUNT = ENEMY_ROWS * ENEMY_COLS;
const int BULLET_COUNT = 3, ENEMY_BULLET_COUNT = 1;
const int EXPLOSION_COUNT = 32;
const int BG_ENEMIES = 15;

// --- STRUCTS ---
struct Enemy { float x, y; bool alive = true; int lives = 1; int blinkTimer = 0; };
struct Bullet { float x, y, angle = 0.0f; bool active = false; };
struct Player { float x = 400.0f, y = 550.0f; int lives = 3, blinkTimer = 0; };
struct Explosion { float x, y; int timeLeft; bool active = false; ExplosionType type; };
struct HighscoreEntry { char name[MAX_LEN + 1]; int score; int wave; };
struct BgEnemy { float x, y, speed; unsigned color; };

// --- GLOBAL VARIABLES ---
GameState gameState = STATE_MENU;
Enemy enemies[ENEMY_COUNT]; Bullet bullets[BULLET_COUNT], enemyBullets[ENEMY_BULLET_COUNT];
Player player; Explosion explosions[EXPLOSION_COUNT];
BgEnemy bgEnemies[BG_ENEMIES];
int globalTime = 0, gameTime = 0, score = 0, highscore = 0, wave = 1;
float enemySpeedMul = 1.0f, enemyGroupOffsetX = 0.0f, enemyGroupSpeed = 2.0f;
int   enemyGroupDir = 1, enemyMaxLives = 1, gameOverDelay = 0;
bool  playerAlive = true, wasEscDown = false, wasPDown = false, wasSpaceDown = false, wasScoreSaved = false;
char  playerName[MAX_LEN + 1] = ""; int playerNameLen = 0; bool prevKeyState[256] = { 0 };

// --- Anim Backround ---
float bgPlayerX = -100, bgPlayerY = 600, bgPlayerSpeed = 2.0f;


// --- SPRITES AND SOUNDS ---
void* enemySprite = nullptr, * playerSprite = nullptr, * bulletSprite = nullptr;
void* numberSprites[10], * letterSprites[26], * sfxShoot = nullptr, * sfxExplode = nullptr, * sfxHit = nullptr, * sfxGameover = nullptr;

// --- HELPERS ---
unsigned LerpColor(unsigned a, unsigned b, float t) {
    int ar = (a >> 16) & 0xff, ag = (a >> 8) & 0xff, ab = a & 0xff;
    int br = (b >> 16) & 0xff, bg = (b >> 8) & 0xff, bb = b & 0xff;
    int r = int(ar + (br - ar) * t), g = int(ag + (bg - ag) * t), b_ = int(ab + (bb - ab) * t);
    return 0xff000000 | (r << 16) | (g << 8) | b_;
}
const char* GetIngameMusicForWave(int wave) { return MUSIC_INGAME[(wave - 1) % NUM_INGAME_LOOPS]; }

// --- AUDIO ---
void LoadAudio() {
    sfxShoot = LoadSnd("sfx/shoot.wav", false);
    sfxExplode = LoadSnd("sfx/explode.wav", false);
    sfxHit = LoadSnd("sfx/hit.wav", false);
    sfxGameover = LoadSnd("sfx/gameover.wav", false);
}
void UnloadAudio() {
    if (sfxShoot)    FSOUND_Sample_Free((FSOUND_SAMPLE*)sfxShoot);
    if (sfxExplode)  FSOUND_Sample_Free((FSOUND_SAMPLE*)sfxExplode);
    if (sfxHit)      FSOUND_Sample_Free((FSOUND_SAMPLE*)sfxHit);
    if (sfxGameover) FSOUND_Sample_Free((FSOUND_SAMPLE*)sfxGameover);
}
void PlayMusicIfNeeded(const char* fname, float volume, const char** lastMusic) {
    if (!*lastMusic || strcmp(fname, *lastMusic) != 0) { PlayMusic(fname, volume); *lastMusic = fname; }
}

// --- SPRITES ---
void LoadSprites() {
    enemySprite = LoadSprite("gfx/Little Invader.png");
    playerSprite = LoadSprite("gfx/Big Invader.png");
    bulletSprite = LoadSprite("gfx/bullet.png");
    for (int i = 0; i < 10; ++i) {
        char fname[64]; sprintf(fname, "gfx/num%d.png", i);
        numberSprites[i] = LoadSprite(fname);
    }
    for (int i = 0; i < 26; ++i) {
        char fname[64]; sprintf(fname, "gfx/%clet.png", 'a' + i);
        letterSprites[i] = LoadSprite(fname);
    }
}

// --- INITIALIZATION ---
void ResetPlayer() {
    player.x = 400; player.y = 550; player.lives = 3; player.blinkTimer = 0; playerAlive = true;
}
void InitEnemies() {
    int livesThisWave = 1 + wave / 2;
    enemyMaxLives = livesThisWave;
    for (int r = 0; r < ENEMY_ROWS; ++r)
        for (int c = 0; c < ENEMY_COLS; ++c) {
            int idx = r * ENEMY_COLS + c;
            enemies[idx].x = c * 60 + 120; enemies[idx].y = r * 60 + 70;
            enemies[idx].alive = true; enemies[idx].lives = livesThisWave;
        }
    enemyGroupOffsetX = 0; enemyGroupDir = 1; enemySpeedMul = 1.0f + 0.25f * ((wave >= 3) ? ((wave - 1) / 2) : 0);
}
void InitBullets() { for (int i = 0; i < BULLET_COUNT; ++i) bullets[i].active = false; for (int i = 0; i < ENEMY_BULLET_COUNT; ++i) enemyBullets[i].active = false; }
void InitBackgroundAnim() {
    for (int i = 0; i < BG_ENEMIES; ++i) {
        bgEnemies[i].x = rand() % 800;
        bgEnemies[i].y = 100 + rand() % 400;
        bgEnemies[i].speed = 1.0f + 0.5f * (rand() % 10) / 10.0f;
        int r = 64 + rand() % 192, g = 64 + rand() % 192, b = 64 + rand() % 192;
        bgEnemies[i].color = (0x60 << 24) | (r << 16) | (g << 8) | b;
    }
}
void InitGame() {
    ResetPlayer();
    InitEnemies();
    InitBullets();
    InitBackgroundAnim();
    FILE* f = fopen("highscore.txt", "r");
    if (f) {
        char tempName[32]; int tempScore, tempWave;
        while (fscanf(f, "%31s %d %d", tempName, &tempScore, &tempWave) == 3) if (tempScore > highscore) highscore = tempScore; fclose(f);
    }
}

// --- MENU INPUT ---
void HandleMenuInput(bool escNow) {
    wasScoreSaved = false;
    if (escNow && !wasEscDown) exit(0);
    if (IsKeyDown('I')) { 
        gameState = STATE_INSTRUCTIONS;
        return; 
    }
    if (IsKeyDown(VK_RETURN)) {
        InitGame();
        score = 0; gameTime = 0; wave = 1; playerName[0] = 0; playerNameLen = 0;
        gameState = STATE_NAME_ENTRY;
    }
}

// --- PAUSE INPUT ---
void HandlePauseInput(bool pNow) { if (pNow && !wasPDown) gameState = STATE_PAUSE; }
void HandleUnpauseInput(bool pNow) { if (pNow && !wasPDown) gameState = STATE_PLAY; }

// --- HIGH SCORE FUNCTION PROTOTYPES ---
void SaveTopHighscores(const char* name, int score, int wave);
void LoadHighScore();
void LoadTopHighscores(HighscoreEntry* outArr, int maxEntries);


// --- GAMEOVER INPUT ---
void HandleGameOverInput(bool escNow) {
    if (escNow && !wasEscDown) exit(0);
    if (!wasScoreSaved) {
        PlaySnd(sfxGameover, 1.0f);
        SaveTopHighscores(playerName, score, wave);
        LoadHighScore();
        wasScoreSaved = true;
    }
    if (IsKeyDown(VK_RETURN) || IsKeyDown(VK_SPACE)) { gameState = STATE_MENU; }
}

// --- NAME ENTRY ---
void NameEntryTick() {
    for (int k = 'A'; k <= 'Z'; ++k) {
        if (IsKeyDown(k)) {
            if (!prevKeyState[k] && playerNameLen < MAX_LEN) { playerName[playerNameLen++] = (char)k; playerName[playerNameLen] = 0; }
            prevKeyState[k] = true;
        }
        else prevKeyState[k] = false;
    }
    if (IsKeyDown(VK_BACK)) {
        if (!prevKeyState[VK_BACK] && playerNameLen > 0) playerName[--playerNameLen] = 0;
        prevKeyState[VK_BACK] = true;
    }
    else prevKeyState[VK_BACK] = false;
    if (IsKeyDown(VK_RETURN)) {
        if (!prevKeyState[VK_RETURN] && playerNameLen > 0) { gameState = STATE_PLAY; }
        prevKeyState[VK_RETURN] = true;
    }
    else prevKeyState[VK_RETURN] = false;
}

// --- HERNÝ TICK ---
void HandlePlayerInput() {
    if (IsKeyDown(VK_LEFT))  player.x -= 7;
    if (IsKeyDown(VK_RIGHT)) player.x += 7;
    if (player.x < 100) player.x = 100; if (player.x > 700) player.x = 700;
    static int bulletTimer = 0; if (bulletTimer) --bulletTimer;
    bool spaceNow = IsKeyDown(VK_SPACE);
    if (spaceNow && !wasSpaceDown && bulletTimer == 0) {
        for (int i = 0; i < BULLET_COUNT; ++i)
            if (!bullets[i].active) {
                bullets[i].x = player.x; bullets[i].y = player.y; bullets[i].angle = 0; bullets[i].active = true;
                bulletTimer = 15; PlaySnd(sfxShoot, 1.0f); break;
            }
    } wasSpaceDown = spaceNow;
}

void UpdateBullets() {
    for (int i = 0; i < BULLET_COUNT; ++i) if (bullets[i].active) { bullets[i].y -= 4; if (bullets[i].y < 0) bullets[i].active = false; }
    for (int i = 0; i < ENEMY_BULLET_COUNT; ++i) if (enemyBullets[i].active) { enemyBullets[i].y += 4; if (enemyBullets[i].y > 600) enemyBullets[i].active = false; }
}
void UpdateExplosions() { for (int i = 0; i < EXPLOSION_COUNT; ++i) if (explosions[i].active) if (--explosions[i].timeLeft <= 0) explosions[i].active = false; }
void SpawnExplosion(float x, float y, ExplosionType type) { for (int i = 0; i < EXPLOSION_COUNT; ++i) if (!explosions[i].active) { explosions[i] = { x, y, 15, true, type }; break; } }

void GetEnemyPos(int idx, float& ex, float& ey) {
    int row = idx / ENEMY_COLS;
    float t = gameTime * enemySpeedMul;
    int n1 = t + idx * idx + idx * idx * idx, n2 = t + idx + idx * idx + idx * idx * idx * 3;
    float xo = 0, yo = 0;
    if (((n1 >> 6) & 0x7) == 0x7) xo += (1 - cosf((n1 & 0x7f) / 64.0f * 6.2831f)) * (20 + ((idx * idx) % 9));
    if (((n1 >> 6) & 0x7) == 0x7) yo += (sinf((n1 & 0x7f) / 64.0f * 6.2831f)) * (20 + ((idx * idx) % 9));
    if (((n2 >> 8) & 0xf) == 0xf) yo += (1 - cosf((n2 & 0xff) / 256.0f * 6.2831f)) * (150 + ((idx * idx) % 9));
    ex = enemies[idx].x + enemyGroupOffsetX + xo - 27 / 2; ey = enemies[idx].y + yo - 27 / 2;
}

void UpdateEnemies() {
    enemyGroupOffsetX += enemyGroupSpeed * enemyGroupDir;
    float minX = 99999, maxX = -99999;
    for (int i = 0; i < ENEMY_COUNT; ++i) if (enemies[i].alive) {
        float baseX = enemies[i].x + enemyGroupOffsetX; if (baseX < minX) minX = baseX; if (baseX > maxX) maxX = baseX;
    }
    if (minX < 40 || maxX > 760) enemyGroupDir *= -1;
}

void CheckCollisions() {
    // bullet vs enemy
    for (int b = 0; b < BULLET_COUNT; ++b) if (bullets[b].active)
        for (int e = 0; e < ENEMY_COUNT; ++e) if (enemies[e].alive) {
            float ex, ey; GetEnemyPos(e, ex, ey); float ew = 27, eh = 27; ex -= ew / 2; ey -= eh / 2;
            float bx = bullets[b].x - 5, by = bullets[b].y - 5, bw = 10, bh = 10;
            if (bx < ex + ew && bx + bw > ex && by < ey + eh && by + bh > ey) {
                PlaySnd(sfxHit, 1.0f); enemies[e].lives--;
                if (enemies[e].lives <= 0) { SpawnExplosion(ex, ey, EXPLOSION_ENEMY); enemies[e].alive = false; score += 10; PlaySnd(sfxExplode, 1.0f); }
                bullets[b].active = false; break;
            }
        }
    // enemy vs player
    if (playerAlive && gameOverDelay == 0)
        for (int e = 0; e < ENEMY_COUNT; ++e) if (enemies[e].alive) {
            float ex, ey; GetEnemyPos(e, ex, ey); float ew = 27, eh = 27; ex -= ew / 2; ey -= eh / 2;
            float px = player.x - 45, py = player.y - 45, pw = 90, ph = 90;
            if (ex < px + pw && ex + ew > px && ey < py + ph && ey + eh > py && player.blinkTimer == 0) {
                if (player.lives > 1) { player.lives--; player.blinkTimer = 60; PlaySnd(sfxHit, 1.0f); }
                else { SpawnExplosion(player.x, player.y, EXPLOSION_PLAYER); PlaySnd(sfxExplode, 0.9f); playerAlive = false; gameOverDelay = 100; }
                break;
            }
        }
    // enemy bullet vs player
    for (int i = 0; i < ENEMY_BULLET_COUNT; ++i) if (enemyBullets[i].active && playerAlive && player.blinkTimer == 0) {
        float bx = enemyBullets[i].x - 5, by = enemyBullets[i].y - 5, bw = 10, bh = 10;
        float px = player.x - 45, py = player.y - 45, pw = 90, ph = 90;
        if (bx < px + pw && bx + bw > px && by < py + ph && by + bh > py) {
            enemyBullets[i].active = false;
            if (player.lives > 1) { player.lives--; player.blinkTimer = 60; }
            else { SpawnExplosion(player.x, player.y, EXPLOSION_PLAYER); PlaySnd(sfxExplode, 0.9f); playerAlive = false; gameOverDelay = 100; }
        }
    }
}

void CheckNewWave() {
    bool allDead = true; for (int e = 0; e < ENEMY_COUNT; ++e) if (enemies[e].alive) { allDead = false; break; }
    if (allDead) { wave++; InitEnemies(); InitBullets(); }
    static int enemyShootTimer = 0;
    if (--enemyShootTimer <= 0) {
        enemyShootTimer = 35 + rand() % 50;
        int bottomInCol[ENEMY_COLS] = { -1 };
        for (int c = 0; c < ENEMY_COLS; ++c)
            for (int r = ENEMY_ROWS - 1; r >= 0; --r) { int idx = r * ENEMY_COLS + c; if (enemies[idx].alive) { bottomInCol[c] = idx; break; } }
        int colsWithEnemy[ENEMY_COLS], n = 0;
        for (int c = 0; c < ENEMY_COLS; ++c) if (bottomInCol[c] != -1) colsWithEnemy[n++] = c;
        if (n > 0) {
            int chosenCol = colsWithEnemy[rand() % n], idx = bottomInCol[chosenCol];
            for (int i = 0; i < ENEMY_BULLET_COUNT; ++i) if (!enemyBullets[i].active) {
                float ex, ey; GetEnemyPos(idx, ex, ey);
                enemyBullets[i].x = ex + 13.5f; enemyBullets[i].y = ey + 27.0f; enemyBullets[i].angle = 0; enemyBullets[i].active = true; break;
            }
        }
    }
}

// --- RENDER ---
void DrawRect(float x, float y, float w, float h, unsigned color = 0xffffff00)
{
    void* pixel = LoadSprite("gfx/pixel.png"); // 1x1 px biely pixel
    DrawSprite(pixel, x, y, w, 2, 0, color);           // Top
    DrawSprite(pixel, x, y + h - 2, w, 2, 0, color);   // Bottom
    DrawSprite(pixel, x, y, 2, h, 0, color);           // Left
    DrawSprite(pixel, x + w - 2, y, 2, h, 0, color);   // Right
}

void DrawTextSpriteAnim(const char* text, int x, int y, int w = 20, int h = 20, int spacing = 2, int t = 0)
{
    int xOffset = 0;
    for (int i = 0; text[i]; ++i) {
        if (text[i] == ' ') {
            xOffset += (int)(w * 0.6);
            continue;
        }
        char ch = toupper(text[i]);
        if (ch >= 'A' && ch <= 'Z') {
            int idx = ch - 'A';
            if (letterSprites[idx]) {
                float yAnim = y + sinf((t * 0.15f) + i * 0.5f) * 8.0f; // height and speed of the wave
                DrawSprite(letterSprites[idx], x + xOffset, yAnim, w, h, 0, 0xffffffff);
            }
        }
        xOffset += w + spacing;
    }
}

void DrawTextSpritePulse(const char* text, int x, int y, int w = 20, int h = 20, int spacing = 2, int t = 0)
{
    int xOffset = 0;
    for (int i = 0; text[i]; ++i) {
        if (text[i] == ' ') {
            xOffset += (int)(w * 0.6);
            continue;
        }
        char ch = toupper(text[i]);
        if (ch >= 'A' && ch <= 'Z') {
            int idx = ch - 'A';
            if (letterSprites[idx]) {
                float scale = 1.0f + 0.1f * sinf((t * 0.2f) + i * 0.4f);
                DrawSprite(letterSprites[idx], x + xOffset, y, w * scale, h * scale, 0, 0xffffffff);
            }
        }
        xOffset += w + spacing;
    }
}

void DrawTextSpriteColorWave(const char* text, int x, int y, int w = 20, int h = 20, int spacing = 2, int t = 0)
{
    int xOffset = 0;
    for (int i = 0; text[i]; ++i) {
        if (text[i] == ' ') {
            xOffset += (int)(w * 0.6);
            continue;
        }
        char ch = toupper(text[i]);
        if (ch >= 'A' && ch <= 'Z') {
            int idx = ch - 'A';
            if (letterSprites[idx]) {
                // Create a different phase for each character based on index i and time t
                float phase = (t * 0.10f + i * 0.5f);
                int r = (int)(128 + 127 * sinf(phase));
                int g = (int)(128 + 127 * sinf(phase + 2.1f)); 
                int b = (int)(128 + 127 * sinf(phase + 4.2f)); 

                unsigned color =
                    (0xFF << 24) |     // alfa
                    ((r & 0xFF) << 16) |
                    ((g & 0xFF) << 8) |
                    (b & 0xFF);

                DrawSprite(letterSprites[idx], x + xOffset, y, w, h, 0, color);
            }
        }
        xOffset += w + spacing;
    }
}

void DrawEnemies()
{
    for (int i = 0; i < ENEMY_COUNT; ++i) {
        if (!enemies[i].alive) continue;
        float ex, ey;
        GetEnemyPos(i, ex, ey);

        // Color based on HP
        unsigned color = 0xff00ff00;
        if (enemyMaxLives > 1) {
            float hpRatio = (float)(enemies[i].lives - 1) / (enemyMaxLives - 1);
            if (hpRatio > 0.5f) {
                float t = (hpRatio - 0.5f) / 0.5f;
                color = LerpColor(0xffffff00, 0xff00ff20, t); // yellow→green
            }
            else {
                float t = hpRatio / 0.5f;
                color = LerpColor(0xffff4040, 0xffffff00, t); // red→yellow
            }
        }
        DrawSprite(enemySprite, ex, ey, 27, 27, 0, color);
    }
}

void DrawPlayer()
{
    if (!playerAlive) return;
    // Blink (alternate frame, e.g. every 5 frames)
    if (player.blinkTimer > 0 && (player.blinkTimer / 5) % 2 == 0)
        return;
    DrawSprite(playerSprite, player.x, player.y, 50, 50, 3.141592f + sinf(gameTime * 0.1f) * 0.1f, 0xffffffff);
}

void DrawBullets()
{
    for (int i = 0; i < BULLET_COUNT; ++i) {
        if (!bullets[i].active) continue;
        DrawSprite(bulletSprite, bullets[i].x, bullets[i].y, 10, 10, bullets[i].angle += 0.1f, 0xffffffff);
    }

    for (int i = 0; i < ENEMY_BULLET_COUNT; ++i) {
        if (!enemyBullets[i].active) continue;
        DrawSprite(bulletSprite, enemyBullets[i].x, enemyBullets[i].y, 10, 10, enemyBullets[i].angle += 0.1f, 0xffff5050); // red enemy bullets
    }
}

void DrawExplosions() {
    for (int i = 0; i < EXPLOSION_COUNT; ++i) {
        if (!explosions[i].active) continue;
        float progress = 1.0f - explosions[i].timeLeft / 15.0f;
        float size = 30 + 50 * progress;
        int alpha = 255 * (1.0f - progress);
        unsigned color = (alpha << 24) | 0xffff4040; // yellow or white

        void* spr = (explosions[i].type == EXPLOSION_ENEMY) ? enemySprite : playerSprite;
        DrawSprite(spr, explosions[i].x, explosions[i].y, size, size, 0, color);
    }
}

void DrawBackgroundAnim() {
    // Enemy movement from right to left
    for (int i = 0; i < BG_ENEMIES; ++i) {
        bgEnemies[i].x -= bgEnemies[i].speed;
        if (bgEnemies[i].x < -50) { // when it goes out of bounds, reset to the right
            bgEnemies[i].x = 850;
            bgEnemies[i].y = 100 + rand() % 400;
            bgEnemies[i].speed = 1.0f + 0.5f * (rand() % 10) / 10.0f;
        }
        DrawSprite(enemySprite, bgEnemies[i].x, bgEnemies[i].y, 27, 27, 0, bgEnemies[i].color);
    }
    // Player runs from left to right
    bgPlayerX += bgPlayerSpeed;
    if (bgPlayerX > 850) {
        bgPlayerX = -100;
        bgPlayerY = 400 + rand() % 120;
    }
    DrawSprite(playerSprite, bgPlayerX, bgPlayerY, 50, 50, 0, 0x60ffffff);
}

// Draws arbitrary text from letter sprites
void DrawTextSprite(const char* text, int x, int y, int w = 20, int h = 20, int spacing = 2)
{
    int xOffset = 0;
    for (int i = 0; text[i]; ++i) {
        if (text[i] == ' ') {
            xOffset += (int)(w * 0.6);
            continue;
        }
        char ch = toupper(text[i]);
        if (ch >= 'A' && ch <= 'Z') {
            int idx = ch - 'A';
            if (letterSprites[idx])
                DrawSprite(letterSprites[idx], x + xOffset, y, w, h, 0, 0xffffffff);
        }
        xOffset += w + spacing;
    }
}

// Draws a number
void DrawNumber(int number, int x, int y, int w = 20, int h = 20)
{
    char buf[16];
    sprintf(buf, "%d", number);
    for (int i = 0; buf[i]; ++i) {
        int digit = buf[i] - '0';
        if (digit >= 0 && digit <= 9)
            DrawSprite(numberSprites[digit], x + i * w, y, w, h, 0, 0xffffffff);
    }
}

void DrawNameEntry() {
    DrawBackgroundAnim();
    // Nastav rozmery písma
    int charWidth = 22;
    int spacing = 4;

    // Spočítaj šírku mena v pixeloch
    int namePixelWidth = playerNameLen * (charWidth + spacing);

    // Vypočítať X pre stred
    int nameX = 400 - namePixelWidth / 2; // (800/2) - polovica šírky

    // Nápis hore
    DrawTextSpritePulse("ENTER YOUR NAME:", 220, 200, 20, 20, 4, globalTime);

    // Samotné meno v strede
    DrawTextSprite(playerName, nameX, 340, charWidth, 22, spacing);
}

void DrawMenu()
{
    DrawBackgroundAnim();
    DrawTextSpritePulse("SPACE INVADERS", 150, 150, 26, 26, 15, globalTime);
    DrawTextSpriteColorWave("PRESS ENTER TO START", 200, 450, 18, 18, 3, globalTime);
    DrawTextSprite("PRESS I FOR INSTRUCTIONS", 200, 550, 14, 14, 2);

}

void DrawInstructions()
{
    DrawBackgroundAnim();
    DrawTextSpritePulse("INSTRUCTIONS", 180, 120, 28, 28, 6, globalTime);

    int y = 210;
    DrawTextSprite("MOVE:   LEFT / RIGHT ARROW", 120, y, 16, 16, 5); y += 40;
    DrawTextSprite("SHOOT:  SPACE", 120, y, 16, 16, 5); y += 40;
    DrawTextSprite("PAUSE:  P", 120, y, 16, 16, 5); y += 40;
    DrawTextSprite("MENU:   ESC", 120, y, 16, 16, 5); y += 40;
    DrawTextSprite("ENTER:  CONFIRM / START", 120, y, 16, 16, 5); y += 50;
    DrawTextSprite("ESC TO BACK", 670, 580, 10, 10, 2);
}


void DrawGameOver()
{
    DrawBackgroundAnim();
    DrawTextSpriteAnim("GAME OVER", 240, 130, 32, 32, 6, globalTime);
    DrawTextSprite("YOUR SCORE", 200, 250, 18, 18, 5);
    DrawNumber(score, 550, 250, 16, 16);

    // TOP 3 Highscore
    DrawTextSprite("TOP 3", 340, 320, 18, 18, 5);
    HighscoreEntry top3[3] = {};
    LoadTopHighscores(top3, 3);

    for (int i = 0; i < 3; ++i) {
        if (top3[i].score <= 0) break;

        // Position number (ranking number)
        DrawNumber(i + 1, 150, 360 + i * 30, 14, 14);

        // Name
        DrawTextSprite(top3[i].name, 180, 360 + i * 30, 16, 16, 2);

        // Score
        DrawNumber(top3[i].score, 500, 360 + i * 30, 16, 16);

        // Wave
        DrawTextSprite("W", 600, 360 + i * 30, 16, 16, 2);
        DrawNumber(top3[i].wave, 650, 360 + i * 30, 14, 14);
    }

    DrawTextSpriteColorWave("PRESS ENTER TO RESTART", 180, 500, 18, 18, 3, globalTime);
    DrawTextSprite("ESC TO QUIT", 670, 580, 10, 10, 2);
}

void DrawHUD() {
    DrawTextSprite("HIGH SCORE", 20, 20, 14, 14, 2);
    DrawNumber(highscore, 20, 50, 12, 12);
    DrawTextSprite("SCORE", 720, 20, 14, 14, 3);
    DrawNumber(score, 750, 50, 12, 12);
    DrawTextSprite("SPACE INVADERS", 200, 20, 20, 20, 10);
    DrawTextSprite("WAVE", 20, 580, 10, 10, 4);
    DrawNumber(wave, 100, 580, 10, 10);
    DrawTextSprite("LIVES", 700, 580, 10, 10, 2);
    DrawNumber(player.lives, 770, 580, 10, 10);
}

void DrawPause()
{
    DrawBackgroundAnim();
    DrawTextSpriteAnim("PAUSED", 280, 300, 30, 30, 15, globalTime);
    DrawTextSprite("P TO BACK", 690, 580, 10, 10, 2);
}

void DrawAll() {
    DrawHUD();
    DrawEnemies();
    DrawPlayer();
    DrawBullets();
    DrawExplosions();
}

// --- HIGH SCORE ---
void LoadHighScore() {
    highscore = 0;
    FILE* f = fopen("highscore.txt", "r");
    if (f) {
        char tempName[32];
        int tempScore, tempWave;
        while (fscanf(f, "%31s %d %d", tempName, &tempScore, &tempWave) == 3) {
            if (tempScore > highscore) highscore = tempScore;
        }
        fclose(f);
    }
}

void LoadTopHighscores(HighscoreEntry* outArr, int maxEntries) {
    FILE* f = fopen("highscore.txt", "r");
    if (!f) return;
    int count = 0;
    while (count < maxEntries && !feof(f)) {
        HighscoreEntry entry = {};
        if (fscanf(f, "%16s %d %d", entry.name, &entry.score, &entry.wave) == 3) {
            outArr[count++] = entry;
        }
    }
    fclose(f);

    for (int i = 0; i < count; ++i)
        for (int j = i + 1; j < count; ++j)
            if (outArr[j].score > outArr[i].score) {
                HighscoreEntry tmp = outArr[i];
                outArr[i] = outArr[j];
                outArr[j] = tmp;
            }
}

void SaveTopHighscores(const char* name, int score, int wave) {
    // Load all previous records + add current one
    HighscoreEntry scores[32] = {};
    int count = 0;

    FILE* f = fopen("highscore.txt", "r");
    if (f) {
        while (count < 32 && fscanf(f, "%16s %d %d", scores[count].name, &scores[count].score, &scores[count].wave) == 3)
            count++;
        fclose(f);
    }

    // Add current record
    strncpy(scores[count].name, name, MAX_LEN);
    scores[count].name[MAX_LEN] = 0;
    scores[count].score = score;
    scores[count].wave = wave;
    count++;

    // Sort by score (best on top)
    for (int i = 0; i < count; ++i)
        for (int j = i + 1; j < count; ++j)
            if (scores[j].score > scores[i].score) {
                HighscoreEntry t = scores[i];
                scores[i] = scores[j];
                scores[j] = t;
            }

    // Overwrite the file with top 3 only
    f = fopen("highscore.txt", "w");
    if (f) {
        for (int i = 0; i < count && i < 3; ++i) {
            fprintf(f, "%s %d %d\n", scores[i].name, scores[i].score, scores[i].wave);
        }
        fclose(f);
    }
}

void GameTick() {
    ++gameTime; if (player.blinkTimer > 0) player.blinkTimer--;
    HandlePlayerInput();
    UpdateBullets();
    UpdateEnemies();
    CheckCollisions();
    UpdateExplosions();
    CheckNewWave();
    if (IsKeyDown(VK_ESCAPE)) { gameState = STATE_MENU; return; }
    if (gameOverDelay > 0) { gameOverDelay--; if (gameOverDelay == 0) { gameState = STATE_GAMEOVER; } }
}

// --- MAIN LOOP ---
void MainLoop()
{
    LoadAudio(); LoadSprites(); InitGame();
    static const char* currentMusic = nullptr;
    while (!WantQuit()) {
        bool escNow = IsKeyDown(VK_ESCAPE), pNow = IsKeyDown('P');
        switch (gameState) {
        case STATE_MENU:      PlayMusicIfNeeded(MUSIC_MENU, 0.8f, &currentMusic);      HandleMenuInput(escNow);      DrawMenu(); break;
        case STATE_INSTRUCTIONS:    DrawInstructions();     if (IsKeyDown(VK_ESCAPE) || IsKeyDown(VK_RETURN)) { gameState = STATE_MENU; } break;
        case STATE_NAME_ENTRY:PlayMusicIfNeeded(MUSIC_MENU, 0.8f, &currentMusic);      NameEntryTick();               DrawNameEntry(); break;
        case STATE_PLAY:      PlayMusicIfNeeded(GetIngameMusicForWave(wave), 0.8f, &currentMusic);
            HandlePauseInput(pNow); GameTick(); DrawAll(); break;
        case STATE_PAUSE:     DrawPause(); HandleUnpauseInput(pNow); break;
        case STATE_GAMEOVER:  PlayMusicIfNeeded(MUSIC_GAMEOVER, 0.8f, &currentMusic);  HandleGameOverInput(escNow);   DrawGameOver(); break;
        }
        wasEscDown = escNow; wasPDown = pNow; ++globalTime; Flip();
    }
    UnloadAudio();
}



// --- GAME ---
void Game() { MainLoop(); }

