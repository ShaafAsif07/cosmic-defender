#include "raylib.h"
#include <cstdlib>
#include <cstring>
#include <cctype>
#include <ctime>
#include <cmath>
#include <algorithm>
#include <fstream>

using namespace std;

// ==========================================
// READABLE FONT SUPPORT
// All DrawText / MeasureText calls below automatically use this font.
// Put your own "font.ttf" next to the .exe to override it.
// ==========================================
Font gFont = { 0 };
bool gFontLoaded = false;

float FontSpacing(int size) { return size * 0.05f; }

void GameDrawText(const char* text, int x, int y, int size, Color col) {
    DrawTextEx(gFont, text, { (float)x, (float)y }, (float)size, FontSpacing(size), col);
}

int GameMeasureText(const char* text, int size) {
    return (int)MeasureTextEx(gFont, text, (float)size, FontSpacing(size)).x;
}

// Redirect raylib's tiny default-font calls to our font
#define DrawText GameDrawText
#define MeasureText GameMeasureText

void DrawTextCentered(const char* text, int centerX, int y, int size, Color col) {
    GameDrawText(text, centerX - GameMeasureText(text, size) / 2, y, size, col);
}

void LoadGameFont() {
    gFont = GetFontDefault();   // fallback if no TTF is found
    const char* paths[] = {
        "font.ttf",
        "fonts/font.ttf",
        "C:/Windows/Fonts/bahnschrift.ttf",
        "C:/Windows/Fonts/segoeuib.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/consolab.ttf",
        "/System/Library/Fonts/Supplemental/Arial Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
    };
    for (int i = 0; i < (int)(sizeof(paths) / sizeof(paths[0])); ++i) {
        if (FileExists(paths[i])) {
            Font f = LoadFontEx(paths[i], 64, 0, 0);
            if (f.texture.id != 0) {
                gFont = f;
                gFontLoaded = true;
                SetTextureFilter(gFont.texture, TEXTURE_FILTER_BILINEAR);
                break;
            }
        }
    }
}

// ==========================================
// CONSTANTS & DIMENSIONS
// ==========================================
const int SCREEN_WIDTH = 1000;
const int SCREEN_HEIGHT = 700;
const int ARENA_WIDTH = 680;
const int ARENA_HEIGHT = SCREEN_HEIGHT;

const int MAX_PROJECTILES = 60;
const int MAX_HAZARDS = 25;
const int MAX_DROPS = 10;
const int MAX_STARS = 90;
const int MAX_PARTICLES = 300;
const int LEADERBOARD_CAPACITY = 5;

// ---- Level system ----
const int BOSS_WAVE = 5;      // last level = boss
const int MAX_EMP = 3;        // max EMP charges player can hold

// Score needed to finish level 1,2,3,4 (level 5 = boss, no score target)
const int LEVEL_TARGET[BOSS_WAVE] = { 300, 800, 1400, 2100, 0 };

// ==========================================
// GAME DATA STRUCTURES
// ==========================================
enum GameState {
    STATE_MENU,
    STATE_PLAYING,
    STATE_INSTRUCTIONS,
    STATE_LEADERBOARD,
    STATE_GAMEOVER,
    STATE_VICTORY
};

struct ShipEntity {
    Rectangle rect;
    float speed;
    int shields;      // 0 to 100%
    bool spreadShot;
    int spreadTimer;
    int empCharges;
};

struct Projectile {
    Rectangle rect;
    float speed;
    bool active;
};

struct Hazard {
    Rectangle rect;
    int type;        // 1: Asteroid, 2: Raider, 3: Boss, 4: Fast Drone, 5: Heavy Cruiser
    int hp;
    int maxHp;
    int points;
    float speedX;
    float speedY;
    bool active;
    // ---- visual only ----
    float rot;       // rotation angle (degrees) for asteroids
    float rotSpeed;
    int seed;        // makes every asteroid look different
    int flash;       // white flash when hit
};

struct SalvageDrop {
    Rectangle rect;
    int type;        // 1: Shield Kit, 2: Spread Shot Battery
    float speedY;
    bool active;
};

struct Star {
    Vector2 pos;
    float speed;
    float size;
};

struct Particle {
    Vector2 pos;
    Vector2 vel;
    float life;
    float maxLife;
    float size;
    Color color;
    bool active;
};

struct ScoreEntry {
    char initials[4];
    int score;
};

// Theme = look of one level (background + enemy colors)
struct LevelTheme {
    const char* name;
    Color bgTop;
    Color bgBottom;
    Color starColor;
    Color nebula;
    Color accent;
    Color asteroidColor;
    Color raiderColor;
};

// Index 0 = Level 1 ... Index 4 = Level 5
LevelTheme themes[BOSS_WAVE] = {
    { "STARRY NIGHT",{ 4, 6, 24, 255 },{ 18, 24, 64, 255 },  WHITE,{ 70, 100, 220, 255 }, SKYBLUE,{ 150, 120, 95, 255 },{ 210, 70, 210, 255 } },
    { "CRIMSON NEBULA",{ 30, 4, 12, 255 },{ 92, 14, 36, 255 },  PINK,{ 230, 60, 90, 255 },{ 255, 150, 60, 255 },{ 150, 70, 55, 255 },{ 40, 225, 205, 255 } },
    { "TOXIC FIELD",{ 4, 22, 12, 255 },{ 12, 66, 32, 255 },  LIME,{ 90, 255, 130, 255 },{ 220, 255, 80, 255 },{ 100, 120, 55, 255 },{ 255, 225, 60, 255 } },
    { "ICE BELT",{ 6, 14, 42, 255 },{ 34, 78, 130, 255 },{ 210, 238, 255, 255 },{ 120, 200, 255, 255 },{ 170, 130, 255, 255 },{ 175, 212, 238, 255 },{ 255, 90, 125, 255 } },
    { "BOSS ZONE",{ 18, 0, 24, 255 },{ 74, 6, 40, 255 },   GOLD,{ 255, 40, 120, 255 }, RED,{ 125, 62, 62, 255 },{ 255, 140, 40, 255 } }
};

// ==========================================
// GLOBAL STATE
// ==========================================
GameState currentState = STATE_MENU;
ShipEntity starship;
Projectile lasers[MAX_PROJECTILES];
Hazard hazards[MAX_HAZARDS];
SalvageDrop drops[MAX_DROPS];
Star stars[MAX_STARS];
Particle particles[MAX_PARTICLES];
ScoreEntry leaderboard[LEADERBOARD_CAPACITY];

int currentWave = 1;
int scoreTotal = 0;
bool isPaused = false;

// Level start banner
int levelBannerTimer = 0;

// Visual effect timers
float gT = 0.0f;       // global time in seconds (for animations)
int shakeTimer = 0;    // screen shake
int empTimer = 0;      // EMP shockwave
float empX = 0, empY = 0;

// Alert / Diagnostic Banner
char diagMsg[64] = "";
int diagTimer = 0;
Color diagColor = GREEN;

// User Initials Input Buffer
char inputInitials[4] = "\0";
int letterCount = 0;

// Audio Sounds
Sound sndLaser;
Sound sndExplosion;
Sound sndEmp;
Sound sndPowerup;

// ==========================================
// SMALL DRAWING HELPERS
// ==========================================
float Clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

Color MixColor(Color a, Color b, float t) {
    t = Clamp01(t);
    return Color{ (unsigned char)(a.r + (b.r - a.r) * t),
                  (unsigned char)(a.g + (b.g - a.g) * t),
                  (unsigned char)(a.b + (b.b - a.b) * t),
                  (unsigned char)(a.a + (b.a - a.a) * t) };
}

unsigned char ClampByte(float v) { return (unsigned char)(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v)); }

// f < 1 = darker, f > 1 = lighter
Color ShadeColor(Color c, float f) {
    return Color{ ClampByte(c.r * f), ClampByte(c.g * f), ClampByte(c.b * f), c.a };
}

// Triangle that always has the right winding order (so it is never invisible)
void Tri(Vector2 a, Vector2 b, Vector2 c, Color col) {
    float cr = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (cr < 0) DrawTriangle(a, c, b, col);
    else DrawTriangle(a, b, c, col);
}

// Soft glow made from stacked transparent circles
void DrawGlow(float cx, float cy, float r, Color c, float a) {
    for (int k = 5; k >= 1; --k) {
        DrawCircle((int)cx, (int)cy, r * k / 5.0f, Fade(c, a));
    }
}

// Ball with light coming from the top-left (looks like a planet/moon)
void DrawSphereShaded(float cx, float cy, float r, Color dark, Color light) {
    const int steps = 8;
    for (int k = 0; k < steps; ++k) {
        float f = (float)k / (float)(steps - 1);
        float rad = r * (1.0f - 0.09f * k);
        float off = -r * 0.05f * k;
        DrawCircle((int)(cx + off), (int)(cy + off), rad, MixColor(dark, light, f));
    }
}

// Slow floating dots (spores rising / snow falling)
void DrawFloaters(int count, Color c, float speed, bool rising, float baseSize) {
    float cycle = SCREEN_HEIGHT + 40.0f;
    for (int i = 0; i < count; ++i) {
        float seed = i * 37.13f;
        float x = fmodf(seed * 13.7f, (float)ARENA_WIDTH) + sinf(gT * 0.8f + i) * 18.0f;
        float spd = speed * (0.6f + 0.4f * fmodf(i * 0.37f, 1.0f));
        float y = fmodf(seed * 9.3f + gT * spd, cycle) - 20.0f;
        if (rising) y = SCREEN_HEIGHT - y;
        float s = baseSize + (i % 3) * 0.8f;
        DrawCircle((int)x, (int)y, s * 2.2f, Fade(c, 0.12f));
        DrawCircle((int)x, (int)y, s, Fade(c, 0.7f));
    }
}

// ==========================================
// PARTICLES (explosions & sparks)
// ==========================================
void SpawnBurst(float x, float y, Color baseCol, int count, float spd) {
    for (int n = 0; n < count; ++n) {
        for (int i = 0; i < MAX_PARTICLES; ++i) {
            if (!particles[i].active) {
                float a = (float)(rand() % 628) / 100.0f;
                float s = 40.0f + (float)(rand() % (int)spd);
                particles[i].active = true;
                particles[i].pos = { x, y };
                particles[i].vel = { cosf(a) * s, sinf(a) * s };
                particles[i].maxLife = 0.35f + (float)(rand() % 50) / 100.0f;
                particles[i].life = particles[i].maxLife;
                particles[i].size = 1.5f + (float)(rand() % 4);
                int pick = n % 3;
                particles[i].color = (pick == 0) ? YELLOW : (pick == 1 ? ORANGE : baseCol);
                break;
            }
        }
    }
}

void UpdateParticles(float dt) {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        if (!particles[i].active) continue;
        particles[i].pos.x += particles[i].vel.x * dt;
        particles[i].pos.y += particles[i].vel.y * dt;
        particles[i].vel.x *= (1.0f - 1.5f * dt);
        particles[i].vel.y *= (1.0f - 1.5f * dt);
        particles[i].life -= dt;
        if (particles[i].life <= 0) particles[i].active = false;
    }
}

void DrawParticles() {
    for (int i = 0; i < MAX_PARTICLES; ++i) {
        if (!particles[i].active) continue;
        float t = particles[i].life / particles[i].maxLife;
        DrawCircle((int)particles[i].pos.x, (int)particles[i].pos.y, particles[i].size * t + 0.5f, Fade(particles[i].color, t));
    }
}

// ==========================================
// PROCEDURAL AUDIO SYNTHESIZERS
// ==========================================
Sound CreateCustomTone(float freq, float duration, float volume, bool isNoise) {
    int sampleRate = 44100;
    int sampleCount = (int)(sampleRate * duration);
    short* data = (short*)malloc(sampleCount * sizeof(short));

    for (int i = 0; i < sampleCount; ++i) {
        float t = (float)i / (float)sampleRate;
        float decay = 1.0f - (t / duration);
        if (isNoise) {
            float r = ((float)rand() / (float)RAND_MAX) * 2.0f - 1.0f;
            data[i] = (short)(r * 32000.0f * volume * decay);
        }
        else {
            float val = sinf(2.0f * PI * freq * t);
            data[i] = (short)(val * 32000.0f * volume * decay);
        }
    }

    Wave wave = { 0 };
    wave.frameCount = sampleCount;
    wave.sampleRate = sampleRate;
    wave.sampleSize = 16;
    wave.channels = 1;
    wave.data = data;

    Sound snd = LoadSoundFromWave(wave);
    UnloadWave(wave); // Frees the raw buffer memory
    return snd;
}

void InitGameAudio() {
    InitAudioDevice();
    sndLaser = CreateCustomTone(880.0f, 0.08f, 0.35f, false);
    sndExplosion = CreateCustomTone(120.0f, 0.25f, 0.5f, true);
    sndEmp = CreateCustomTone(220.0f, 0.6f, 0.6f, false);
    sndPowerup = CreateCustomTone(1200.0f, 0.18f, 0.4f, false);
}

void CloseGameAudio() {
    UnloadSound(sndLaser);
    UnloadSound(sndExplosion);
    UnloadSound(sndEmp);
    UnloadSound(sndPowerup);
    CloseAudioDevice();
}

// ==========================================
// FILE I/O LEADERBOARD
// ==========================================
void LoadLeaderboard() {
    for (int i = 0; i < LEADERBOARD_CAPACITY; ++i) {
        leaderboard[i].initials[0] = 'N';
        leaderboard[i].initials[1] = '/';
        leaderboard[i].initials[2] = 'A';
        leaderboard[i].initials[3] = '\0';
        leaderboard[i].score = 0;
    }

    ifstream fin("leaderboard.txt");
    if (fin) {
        for (int i = 0; i < LEADERBOARD_CAPACITY; ++i) {
            if (!(fin >> leaderboard[i].initials >> leaderboard[i].score)) {
                break;
            }
        }
        fin.close();
    }
}

void SaveLeaderboard() {
    ofstream fout("leaderboard.txt");
    if (fout) {
        for (int i = 0; i < LEADERBOARD_CAPACITY; ++i) {
            fout << leaderboard[i].initials << " " << leaderboard[i].score << "\n";
        }
        fout.close();
    }
}

void InsertScore(int finalScore, const char init[4]) {
    int idx = -1;
    for (int i = 0; i < LEADERBOARD_CAPACITY; ++i) {
        if (finalScore > leaderboard[i].score) {
            idx = i;
            break;
        }
    }

    if (idx != -1) {
        for (int i = LEADERBOARD_CAPACITY - 1; i > idx; --i) {
            leaderboard[i] = leaderboard[i - 1];
        }
        leaderboard[idx].score = finalScore;
        leaderboard[idx].initials[0] = init[0];
        leaderboard[idx].initials[1] = init[1];
        leaderboard[idx].initials[2] = init[2];
        leaderboard[idx].initials[3] = '\0';
        SaveLeaderboard();
    }
}

// ==========================================
// ARENA & ENTITY INITIALIZATION
// ==========================================
void InitStars() {
    for (int i = 0; i < MAX_STARS; ++i) {
        stars[i].pos = { (float)(rand() % ARENA_WIDTH), (float)(rand() % SCREEN_HEIGHT) };
        stars[i].speed = 1.0f + (float)(rand() % 4);
        stars[i].size = 1.0f + (float)(rand() % 3);
    }
}

// Gives every new enemy its own random look
void SetupVisual(Hazard& h) {
    h.rot = (float)(rand() % 360);
    h.rotSpeed = (float)(rand() % 181) - 90.0f;
    h.seed = rand() % 1000;
    h.flash = 0;
}

void InitWave(int wave) {
    currentWave = wave;
    starship.rect = { (float)(ARENA_WIDTH / 2 - 25), (float)(SCREEN_HEIGHT - 70), 50.0f, 40.0f };
    starship.speed = 420.0f;
    starship.spreadShot = false;
    starship.spreadTimer = 0;
    isPaused = false;
    levelBannerTimer = 180; // show level banner for ~3 seconds
    shakeTimer = 0;
    empTimer = 0;

    if (wave == 1) {
        starship.shields = 100;
        starship.empCharges = 1;
        scoreTotal = 0;
    }
    else {
        // ---- LEVEL COMPLETE BONUS ----
        scoreTotal += 100 + (wave - 2) * 50;                 // 100, 150, 200, 250
        starship.shields = min(100, starship.shields + 20);  // +20% shield
        if (starship.empCharges < MAX_EMP) starship.empCharges++; // +1 EMP
    }

    for (int i = 0; i < MAX_PROJECTILES; ++i) lasers[i].active = false;
    for (int i = 0; i < MAX_HAZARDS; ++i) hazards[i].active = false;
    for (int i = 0; i < MAX_DROPS; ++i) drops[i].active = false;
    for (int i = 0; i < MAX_PARTICLES; ++i) particles[i].active = false;

    // Spawn Boss on last level
    if (wave == BOSS_WAVE) {
        hazards[0].active = true;
        hazards[0].rect = { (float)(ARENA_WIDTH / 2 - 120), 40.0f, 240.0f, 70.0f };
        hazards[0].type = 3;
        hazards[0].hp = 60;
        hazards[0].maxHp = 60;
        hazards[0].points = 500;
        hazards[0].speedX = 160.0f;
        hazards[0].speedY = 0.0f;
        SetupVisual(hazards[0]);
    }
}

// ==========================================
// SPAWNING ACTIONS
// ==========================================
void FireLaser() {
    PlaySound(sndLaser);
    if (!starship.spreadShot) {
        for (int i = 0; i < MAX_PROJECTILES; ++i) {
            if (!lasers[i].active) {
                lasers[i].active = true;
                lasers[i].rect = { starship.rect.x + starship.rect.width / 2.0f - 3.0f, starship.rect.y - 12.0f, 6.0f, 16.0f };
                lasers[i].speed = 650.0f;
                break;
            }
        }
    }
    else {
        int spawned = 0;
        for (int i = 0; i < MAX_PROJECTILES && spawned < 2; ++i) {
            if (!lasers[i].active) {
                lasers[i].active = true;
                float offX = (spawned == 0) ? starship.rect.x + 6.0f : starship.rect.x + starship.rect.width - 12.0f;
                lasers[i].rect = { offX, starship.rect.y - 12.0f, 6.0f, 16.0f };
                lasers[i].speed = 650.0f;
                spawned++;
            }
        }
    }
}

Color EnemyColor(const Hazard& h, const LevelTheme& th) {
    switch (h.type) {
    case 1: return th.asteroidColor;
    case 2: return th.raiderColor;
    case 3: return RED;
    case 4: return LIME;
    default: return GOLD;
    }
}

void TriggerEMP() {
    if (starship.empCharges <= 0) return;

    starship.empCharges--;
    PlaySound(sndEmp);

    const LevelTheme& th = themes[currentWave - 1];
    for (int i = 0; i < MAX_HAZARDS; ++i) {
        if (hazards[i].active && hazards[i].type != 3) {
            hazards[i].active = false;
            scoreTotal += hazards[i].points / 2;
            SpawnBurst(hazards[i].rect.x + hazards[i].rect.width / 2, hazards[i].rect.y + hazards[i].rect.height / 2,
                EnemyColor(hazards[i], th), 10, 160);
        }
    }

    empTimer = 40;
    empX = starship.rect.x + starship.rect.width / 2;
    empY = starship.rect.y + starship.rect.height / 2;
    shakeTimer = 10;

    strcpy_s(diagMsg, "TACTICAL EMP DISCHARGED!");
    diagColor = SKYBLUE;
    diagTimer = 90;
}

void SpawnSalvage(float x, float y) {
    if (rand() % 100 < 35) { // 35% drop rate
        for (int i = 0; i < MAX_DROPS; ++i) {
            if (!drops[i].active) {
                drops[i].active = true;
                drops[i].rect = { x, y, 24.0f, 24.0f };
                drops[i].type = (rand() % 2 == 0) ? 1 : 2;
                drops[i].speedY = 120.0f;
                break;
            }
        }
    }
}

void SpawnHazards() {
    if (currentWave == BOSS_WAVE) {
        // Boss fight: occasional debris
        if (rand() % 100 < 4) {
            for (int i = 1; i < MAX_HAZARDS; ++i) {
                if (!hazards[i].active) {
                    hazards[i].active = true;
                    hazards[i].rect = { (float)(20 + rand() % (ARENA_WIDTH - 60)), 120.0f, 32.0f, 32.0f };
                    hazards[i].type = 1;
                    hazards[i].hp = 1;
                    hazards[i].maxHp = 1;
                    hazards[i].points = 15;
                    hazards[i].speedX = 0;
                    hazards[i].speedY = 200.0f;
                    SetupVisual(hazards[i]);
                    break;
                }
            }
        }
        return;
    }

    // Higher level = more enemies + faster enemies
    int rate = 1 + currentWave * 2;                          // L1:3  L2:5  L3:7  L4:9
    float boost = 1.0f + (currentWave - 1) * 0.12f;          // speed multiplier

    if (rand() % 100 < rate) {
        for (int i = 0; i < MAX_HAZARDS; ++i) {
            if (!hazards[i].active) {
                hazards[i].active = true;
                float rx = (float)(20 + rand() % (ARENA_WIDTH - 70));
                int r = rand() % 100;
                hazards[i].speedX = 0;

                if (currentWave >= 4 && r < 15) {
                    // Heavy Cruiser (Level 4+): slow, big, tough
                    hazards[i].rect = { rx, -50.0f, 56.0f, 44.0f };
                    hazards[i].type = 5;
                    hazards[i].hp = 4;
                    hazards[i].maxHp = 4;
                    hazards[i].points = 100;
                    hazards[i].speedY = 90.0f * boost;
                }
                else if (currentWave >= 3 && r < 40) {
                    // Fast Drone (Level 3+): small and quick
                    hazards[i].rect = { rx, -30.0f, 28.0f, 28.0f };
                    hazards[i].type = 4;
                    hazards[i].hp = 1;
                    hazards[i].maxHp = 1;
                    hazards[i].points = 60;
                    hazards[i].speedY = 300.0f * boost;
                }
                else if (r < 70) {
                    hazards[i].rect = { rx, -35.0f, 36.0f, 36.0f };
                    hazards[i].type = 1; // Asteroid
                    hazards[i].hp = 1;
                    hazards[i].maxHp = 1;
                    hazards[i].points = 20;
                    hazards[i].speedY = 150.0f * boost;
                }
                else {
                    hazards[i].rect = { rx, -40.0f, 44.0f, 36.0f };
                    hazards[i].type = 2; // Raider
                    hazards[i].hp = 2;
                    hazards[i].maxHp = 2;
                    hazards[i].points = 40;
                    hazards[i].speedY = 190.0f * boost;
                }
                SetupVisual(hazards[i]);
                break;
            }
        }
    }
}

// ==========================================
// UPDATE LOGIC
// ==========================================
void UpdatePlayingSession(float dt) {
    if (IsKeyPressed(KEY_P)) {
        isPaused = !isPaused;
    }

    if (isPaused) return;

    if (IsKeyPressed(KEY_Q) || IsKeyPressed(KEY_ESCAPE)) {
        currentState = STATE_MENU;
        return;
    }

    // Input Movement
    if (IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A)) {
        starship.rect.x -= starship.speed * dt;
        if (starship.rect.x < 10) starship.rect.x = 10;
    }
    if (IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D)) {
        starship.rect.x += starship.speed * dt;
        if (starship.rect.x + starship.rect.width > ARENA_WIDTH - 10) {
            starship.rect.x = ARENA_WIDTH - 10 - starship.rect.width;
        }
    }

    if (IsKeyPressed(KEY_SPACE)) FireLaser();
    if (IsKeyPressed(KEY_B)) TriggerEMP();

    // Spread Shot Expiration
    if (starship.spreadShot) {
        starship.spreadTimer--;
        if (starship.spreadTimer <= 0) starship.spreadShot = false;
    }

    // Background Stars (faster at higher levels)
    for (int i = 0; i < MAX_STARS; ++i) {
        stars[i].pos.y += stars[i].speed * 0.2f * (1.0f + (currentWave - 1) * 0.1f);   // very slow drift
        if (stars[i].pos.y > SCREEN_HEIGHT) {
            stars[i].pos.y = 0;
            stars[i].pos.x = (float)(rand() % ARENA_WIDTH);
        }
    }

    // Particles / effect timers
    UpdateParticles(dt);
    if (shakeTimer > 0) shakeTimer--;
    if (empTimer > 0) empTimer--;

    const LevelTheme& th = themes[currentWave - 1];

    // Update Lasers
    for (int i = 0; i < MAX_PROJECTILES; ++i) {
        if (lasers[i].active) {
            lasers[i].rect.y -= lasers[i].speed * dt;
            if (lasers[i].rect.y < -20) lasers[i].active = false;
        }
    }

    // Update Salvage Drops
    for (int i = 0; i < MAX_DROPS; ++i) {
        if (drops[i].active) {
            drops[i].rect.y += drops[i].speedY * dt;
            if (drops[i].rect.y > SCREEN_HEIGHT) drops[i].active = false;

            if (CheckCollisionRecs(starship.rect, drops[i].rect)) {
                drops[i].active = false;
                PlaySound(sndPowerup);
                SpawnBurst(drops[i].rect.x + 12, drops[i].rect.y + 12, (drops[i].type == 1) ? GREEN : SKYBLUE, 12, 120);
                if (drops[i].type == 1) {
                    starship.shields = min(100, starship.shields + 25);
                    strcpy_s(diagMsg, "SHIELD CHARGED (+25%)");
                }
                else {
                    starship.spreadShot = true;
                    starship.spreadTimer = 300; // ~5 seconds
                    strcpy_s(diagMsg, "SPREAD LASER ENGAGED!");
                }
                diagColor = GREEN;
                diagTimer = 75;
            }
        }
    }

    // Spawning Hazards
    SpawnHazards();

    // Update Hazards & Collisions
    for (int i = 0; i < MAX_HAZARDS; ++i) {
        if (!hazards[i].active) continue;

        if (hazards[i].flash > 0) hazards[i].flash--;
        hazards[i].rot += hazards[i].rotSpeed * dt;

        if (hazards[i].type == 3) {
            // Boss lateral motion
            hazards[i].rect.x += hazards[i].speedX * dt;
            if (hazards[i].rect.x <= 15 || hazards[i].rect.x + hazards[i].rect.width >= ARENA_WIDTH - 15) {
                hazards[i].speedX *= -1.0f;
            }
        }
        else {
            hazards[i].rect.y += hazards[i].speedY * dt;
            if (hazards[i].rect.y > SCREEN_HEIGHT) {
                hazards[i].active = false;
                starship.shields = max(0, starship.shields - 5); // Base breach penalty
            }
        }

        // Hull Collision with Player
        if (CheckCollisionRecs(starship.rect, hazards[i].rect)) {
            PlaySound(sndExplosion);
            if (hazards[i].type != 3) {
                hazards[i].active = false;
                SpawnBurst(hazards[i].rect.x + hazards[i].rect.width / 2, hazards[i].rect.y + hazards[i].rect.height / 2,
                    EnemyColor(hazards[i], th), 14, 200);
            }
            SpawnBurst(starship.rect.x + 25, starship.rect.y + 15, RED, 10, 160);
            shakeTimer = 14;
            starship.shields = max(0, starship.shields - 25);
            strcpy_s(diagMsg, "CRITICAL HULL IMPACT!");
            diagColor = RED;
            diagTimer = 75;
        }

        // Projectile Collisions
        for (int p = 0; p < MAX_PROJECTILES; ++p) {
            if (lasers[p].active && CheckCollisionRecs(lasers[p].rect, hazards[i].rect)) {
                lasers[p].active = false;
                hazards[i].hp--;
                hazards[i].flash = 5;
                SpawnBurst(lasers[p].rect.x + 3, lasers[p].rect.y, WHITE, 4, 90);

                if (hazards[i].hp <= 0) {
                    hazards[i].active = false;
                    scoreTotal += hazards[i].points;
                    PlaySound(sndExplosion);

                    float ex = hazards[i].rect.x + hazards[i].rect.width / 2;
                    float ey = hazards[i].rect.y + hazards[i].rect.height / 2;
                    if (hazards[i].type == 3) {
                        for (int k = 0; k < 6; ++k) {
                            SpawnBurst(hazards[i].rect.x + (float)(rand() % 240), hazards[i].rect.y + (float)(rand() % 70), ORANGE, 25, 260);
                        }
                        shakeTimer = 25;
                    }
                    else {
                        SpawnBurst(ex, ey, EnemyColor(hazards[i], th), (hazards[i].type == 5) ? 24 : 14, 200);
                        SpawnSalvage(hazards[i].rect.x, hazards[i].rect.y);
                    }
                }
                break;
            }
        }
    }

    if (diagTimer > 0) diagTimer--;
    if (levelBannerTimer > 0) levelBannerTimer--;

    // Victory / Defeat Evaluations
    if (starship.shields <= 0) {
        letterCount = 0;
        inputInitials[0] = '\0';
        currentState = STATE_GAMEOVER;
        return;
    }

    if (currentWave < BOSS_WAVE) {
        // Normal level: go to next level when score target reached
        if (scoreTotal >= LEVEL_TARGET[currentWave - 1]) {
            InitWave(currentWave + 1);
        }
    }
    else if (!hazards[0].active) {
        // Boss defeated
        letterCount = 0;
        inputInitials[0] = '\0';
        currentState = STATE_VICTORY;
    }
}

// ==========================================
// BACKGROUNDS (one unique scene per level)
// ==========================================
void DrawStars(const LevelTheme& th, float warp) {
    for (int i = 0; i < MAX_STARS; ++i) {
        float tw = 0.45f + 0.45f * sinf(gT * 2.5f + i * 1.7f);   // twinkle
        float x = stars[i].pos.x;
        float y = stars[i].pos.y;
        if (warp > 0.01f) {
            // Warp-speed streaks right after a level up
            float len = stars[i].speed * 10.0f * warp + 2.0f;
            DrawLineEx({ x, y - len }, { x, y }, stars[i].size * 0.9f, Fade(th.starColor, 0.8f));
        }
        else {
            DrawCircleV(stars[i].pos, stars[i].size * 0.8f, Fade(th.starColor, tw));
            if (stars[i].size >= 3.0f) {
                DrawLine((int)x - 5, (int)y, (int)x + 5, (int)y, Fade(th.starColor, tw * 0.5f));
                DrawLine((int)x, (int)y - 5, (int)x, (int)y + 5, Fade(th.starColor, tw * 0.5f));
            }
        }
    }
}

// ==========================================
// SLOW-SCROLLING DEEP-SPACE SCENERY (galaxies & planets)
// Everything drifts down very slowly so the ship looks like it is flying.
// ==========================================
Color Col(int r, int g, int b) { return Color{ (unsigned char)r, (unsigned char)g, (unsigned char)b, 255 }; }

struct BgObj {
    int kind;        // 0 planet, 1 ringed planet, 2 gas giant, 3 galaxy, 4 small planet, 5 moon, 6 sun, 7 black hole
    float x, y0;     // x position, starting y
    float r;         // radius
    float speed;     // pixels per second (very slow)
    Color dark;      // planet shadow colour  (galaxy: core colour)
    Color light;     // planet light colour   (galaxy: arm colour)
    Color accent;    // rings / bands / glow
};

const int SCENE_OBJECTS = 8;

BgObj scenes[BOSS_WAVE][SCENE_OBJECTS] = {
    { // Level 1: STARRY NIGHT
        { 3, 150, 40, 100, 5, Col(255,240,210), Col(110,140,255), Col(0,0,0) },
        { 5, 570, 170, 36, 11, Col(110,115,145), Col(235,238,252), Col(0,0,0) },
        { 1, 95, 300, 30, 13, Col(120,65,40), Col(245,195,120), Col(235,205,150) },
        { 3, 530, 430, 75, 4, Col(255,225,255), Col(190,110,255), Col(0,0,0) },
        { 2, 330, 560, 42, 14, Col(40,60,130), Col(150,190,255), Col(210,230,255) },
        { 4, 610, 690, 13, 9, Col(90,40,50), Col(230,120,110), Col(0,0,0) },
        { 3, 250, 800, 60, 6, Col(255,250,230), Col(120,200,255), Col(0,0,0) },
        { 4, 120, 930, 9, 8, Col(40,90,70), Col(140,230,190), Col(0,0,0) }
    },
    { // Level 2: CRIMSON NEBULA
        { 0, 150, 60, 52, 12, Col(70,10,25), Col(240,100,80), Col(0,0,0) },
        { 3, 560, 170, 95, 5, Col(255,220,200), Col(255,90,120), Col(0,0,0) },
        { 1, 470, 330, 32, 13, Col(110,40,10), Col(255,170,80), Col(255,200,120) },
        { 2, 90, 470, 40, 14, Col(90,20,70), Col(240,120,200), Col(255,200,230) },
        { 3, 330, 600, 70, 4, Col(255,240,180), Col(255,150,60), Col(0,0,0) },
        { 5, 600, 740, 24, 10, Col(100,85,95), Col(230,215,220), Col(0,0,0) },
        { 4, 220, 840, 12, 9, Col(60,10,20), Col(220,80,70), Col(0,0,0) },
        { 4, 410, 960, 9, 8, Col(80,30,60), Col(255,140,170), Col(0,0,0) }
    },
    { // Level 3: TOXIC FIELD
        { 6, 500, 70, 44, 9, Col(50,110,20), Col(210,255,90), Col(150,255,60) },
        { 3, 140, 180, 90, 5, Col(240,255,200), Col(90,255,140), Col(0,0,0) },
        { 1, 560, 340, 30, 13, Col(70,90,10), Col(220,240,90), Col(210,255,120) },
        { 0, 110, 470, 40, 12, Col(10,70,50), Col(90,230,170), Col(0,0,0) },
        { 3, 380, 590, 70, 4, Col(255,255,220), Col(60,220,200), Col(0,0,0) },
        { 2, 580, 730, 36, 14, Col(40,80,20), Col(190,240,100), Col(230,255,150) },
        { 4, 250, 830, 12, 9, Col(60,60,10), Col(230,230,90), Col(0,0,0) },
        { 4, 470, 950, 9, 8, Col(20,80,60), Col(120,255,200), Col(0,0,0) }
    },
    { // Level 4: ICE BELT
        { 0, 160, 80, 46, 12, Col(50,100,170), Col(225,248,255), Col(0,0,0) },
        { 3, 540, 190, 95, 5, Col(240,250,255), Col(130,190,255), Col(0,0,0) },
        { 1, 90, 350, 32, 13, Col(70,120,190), Col(230,250,255), Col(200,235,255) },
        { 3, 330, 480, 75, 4, Col(255,240,255), Col(180,130,255), Col(0,0,0) },
        { 5, 590, 620, 26, 10, Col(120,140,165), Col(240,248,255), Col(0,0,0) },
        { 2, 200, 740, 40, 14, Col(40,70,150), Col(160,200,255), Col(220,240,255) },
        { 4, 470, 840, 11, 9, Col(110,50,90), Col(255,150,190), Col(0,0,0) },
        { 4, 70, 960, 9, 8, Col(60,90,120), Col(180,230,255), Col(0,0,0) }
    },
    { // Level 5: BOSS ZONE
        { 7, 340, 240, 46, 7, Col(0,0,0), Col(0,0,0), Col(255,90,40) },
        { 3, 140, 100, 90, 5, Col(255,200,200), Col(255,60,90), Col(0,0,0) },
        { 0, 580, 360, 38, 11, Col(50,5,25), Col(190,60,70), Col(0,0,0) },
        { 1, 100, 470, 30, 13, Col(60,10,10), Col(230,110,60), Col(255,170,90) },
        { 3, 520, 600, 70, 4, Col(255,230,200), Col(200,60,200), Col(0,0,0) },
        { 4, 250, 730, 13, 9, Col(60,10,30), Col(230,90,100), Col(0,0,0) },
        { 4, 620, 830, 9, 8, Col(40,10,50), Col(180,90,220), Col(0,0,0) },
        { 5, 60, 930, 24, 10, Col(90,70,80), Col(220,200,210), Col(0,0,0) }
    }
};

// Spiral galaxy (slowly rotating, seen at an angle)
void DrawGalaxy(float cx, float cy, float R, Color core, Color armCol, float seed) {
    const float squash = 0.42f;

    // soft halo
    for (int k = 5; k >= 1; --k) {
        DrawEllipse((int)cx, (int)cy, R * k / 5.0f * 1.1f, R * k / 5.0f * squash * 1.1f, Fade(armCol, 0.03f));
    }

    float rot = gT * 0.03f + seed;
    for (int a = 0; a < 2; ++a) {
        for (int i = 0; i < 44; ++i) {
            float t = i / 44.0f;
            float ang = rot + a * PI + t * 3.6f;
            float rad = R * (0.1f + 0.9f * t);
            float j = sinf(i * 7.1f + a * 3.0f + seed) * 0.12f;
            Color c = MixColor(core, armCol, t);

            float px = cx + cosf(ang + j) * rad;
            float py = cy + sinf(ang + j) * rad * squash;
            DrawCircle((int)px, (int)py, 2.4f * (1.0f - t) + 0.9f, Fade(c, 0.75f * (1.0f - t * 0.65f)));

            // faint dust along the arm
            float px2 = cx + cosf(ang - 0.18f) * rad * 1.05f;
            float py2 = cy + sinf(ang - 0.18f) * rad * 1.05f * squash;
            DrawCircle((int)px2, (int)py2, 1.2f, Fade(c, 0.35f * (1.0f - t)));
        }
    }

    // bright core
    for (int k = 4; k >= 1; --k) {
        float rr = R * 0.22f * k / 4.0f;
        DrawEllipse((int)cx, (int)cy, rr, rr * (squash + 0.3f), Fade(core, 0.18f));
    }
    DrawCircle((int)cx, (int)cy, 3.0f, Fade(WHITE, 0.9f));
}

// Planet with a ring (back half of the ring is hidden behind the planet)
void DrawRingedPlanet(float cx, float cy, float r, Color dark, Color light, Color ring) {
    float rx = r * 1.9f, ry = r * 0.45f;
    const int segs = 24;

    for (int i = 0; i < segs; ++i) {   // back half
        float a0 = PI + i * PI / segs, a1 = a0 + PI / segs;
        DrawLineEx({ cx + cosf(a0) * rx, cy + sinf(a0) * ry }, { cx + cosf(a1) * rx, cy + sinf(a1) * ry }, 3.0f, Fade(ring, 0.4f));
    }
    DrawGlow(cx, cy, r * 1.8f, light, 0.03f);
    DrawSphereShaded(cx, cy, r, dark, light);
    for (int i = 0; i < segs; ++i) {   // front half
        float a0 = i * PI / segs, a1 = a0 + PI / segs;
        DrawLineEx({ cx + cosf(a0) * rx, cy + sinf(a0) * ry }, { cx + cosf(a1) * rx, cy + sinf(a1) * ry }, 3.0f, Fade(ring, 0.85f));
        DrawLineEx({ cx + cosf(a0) * rx * 0.84f, cy + sinf(a0) * ry * 0.84f }, { cx + cosf(a1) * rx * 0.84f, cy + sinf(a1) * ry * 0.84f }, 2.0f, Fade(ring, 0.5f));
    }
}

// Gas giant with cloud bands
void DrawGasGiant(float cx, float cy, float r, Color dark, Color light, Color band) {
    DrawGlow(cx, cy, r * 1.8f, light, 0.03f);
    DrawSphereShaded(cx, cy, r, dark, light);
    for (int b = -3; b <= 3; ++b) {
        float dy = b * r * 0.28f;
        float hc = sqrtf(max(0.0f, r * r - dy * dy)) * 0.93f;
        DrawLineEx({ cx - hc, cy + dy }, { cx + hc, cy + dy }, r * 0.13f, Fade(band, (b % 2 == 0) ? 0.32f : 0.16f));
    }
}

void DrawBlackHole(float cx, float cy, float r, Color glow) {
    DrawGlow(cx, cy, r * 3.0f, glow, 0.05f);
    for (int j = 0; j < 3; ++j) {
        float a0 = gT * (20.0f + j * 9.0f) + j * 120.0f;
        float in = r * 1.1f + j * r * 0.35f;
        float out = r * 1.22f + j * r * 0.35f;
        DrawRing({ cx, cy }, in, out, a0, a0 + 110.0f, 40, Fade(ORANGE, 0.55f - j * 0.12f));
        DrawRing({ cx, cy }, in, out, a0 + 180.0f, a0 + 270.0f, 40, Fade(RED, 0.4f - j * 0.08f));
    }
    DrawCircle((int)cx, (int)cy, r, BLACK);
    DrawCircleLines((int)cx, (int)cy, r, Fade(ORANGE, 0.6f));
}

void DrawSceneObjects(int wave) {
    const float margin = 160.0f;
    const float period = SCREEN_HEIGHT + 2.0f * margin;

    // pass 0 = far objects (galaxies, black hole), pass 1 = planets in front of them
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < SCENE_OBJECTS; ++i) {
            const BgObj& o = scenes[wave - 1][i];
            if (o.r <= 0.0f) continue;
            bool isFar = (o.kind == 3 || o.kind == 7);
            if ((pass == 0) != isFar) continue;

            float y = fmodf(o.y0 + gT * o.speed, period) - margin;
            if (y + o.r * 2.2f < 0.0f || y - o.r * 2.2f > SCREEN_HEIGHT) continue;

            switch (o.kind) {
            case 0:
                DrawGlow(o.x, y, o.r * 1.8f, o.light, 0.03f);
                DrawSphereShaded(o.x, y, o.r, o.dark, o.light);
                DrawCircle((int)(o.x - o.r * 0.25f), (int)(y + o.r * 0.25f), o.r * 0.18f, Fade(o.dark, 0.5f));
                DrawCircle((int)(o.x + o.r * 0.3f), (int)(y - o.r * 0.2f), o.r * 0.12f, Fade(o.dark, 0.5f));
                break;
            case 1: DrawRingedPlanet(o.x, y, o.r, o.dark, o.light, o.accent); break;
            case 2: DrawGasGiant(o.x, y, o.r, o.dark, o.light, o.accent); break;
            case 3: DrawGalaxy(o.x, y, o.r, o.dark, o.light, i * 1.7f); break;
            case 4:
                DrawGlow(o.x, y, o.r * 2.2f, o.light, 0.04f);
                DrawSphereShaded(o.x, y, o.r, o.dark, o.light);
                break;
            case 5:
                DrawSphereShaded(o.x, y, o.r, o.dark, o.light);
                DrawCircle((int)(o.x - o.r * 0.25f), (int)(y + o.r * 0.3f), o.r * 0.18f, Fade(o.dark, 0.55f));
                DrawCircle((int)(o.x + o.r * 0.3f), (int)(y - o.r * 0.2f), o.r * 0.13f, Fade(o.dark, 0.55f));
                DrawCircle((int)(o.x + o.r * 0.05f), (int)(y + o.r * 0.55f), o.r * 0.1f, Fade(o.dark, 0.55f));
                break;
            case 6: {
                float pulse = 0.5f + 0.5f * sinf(gT * 1.5f);
                DrawGlow(o.x, y, o.r * 2.3f + 12.0f * pulse, o.accent, 0.045f);
                DrawSphereShaded(o.x, y, o.r, o.dark, o.light);
            } break;
            case 7: DrawBlackHole(o.x, y, o.r, o.accent); break;
            }
        }
    }
}

// Extra level-specific effects on top of the scrolling scenery
void DrawLevelDecor(int wave) {
    DrawSceneObjects(wave);

    switch (wave) {
    case 1: { // shooting star
        float ph = fmodf(gT, 8.0f);
        if (ph < 0.9f) {
            float p = ph / 0.9f;
            Vector2 head = { 60.0f + p * 420.0f, 30.0f + p * 210.0f };
            Vector2 tail = { head.x - 70.0f, head.y - 35.0f };
            DrawLineEx(tail, head, 2.0f, Fade(WHITE, 1.0f - p));
            DrawCircleV(head, 2.5f, Fade(WHITE, 1.0f - p));
        }
    } break;

    case 3: // rising spores
        DrawFloaters(18, Color{ 160, 255, 90, 255 }, 28.0f, true, 1.5f);
        break;

    case 4: { // aurora + snow
        for (int x = 0; x < ARENA_WIDTH + 8; x += 8) {
            float top = 110.0f + sinf(x * 0.012f + gT * 0.6f) * 45.0f + sinf(x * 0.031f - gT * 0.9f) * 18.0f;
            float hgt = 110.0f + sinf(x * 0.02f + gT * 0.4f) * 40.0f;
            Color c = MixColor(Color{ 80, 255, 180, 255 }, Color{ 160, 120, 255, 255 }, 0.5f + 0.5f * sinf(x * 0.008f + gT * 0.3f));
            DrawRectangleGradientV(x, (int)top, 8, (int)hgt, Fade(c, 0.0f), Fade(c, 0.22f));
        }
        DrawFloaters(30, Color{ 235, 245, 255, 255 }, 40.0f, false, 1.2f);
    } break;

    case 5: { // red pulse + lightning flicker
        float pulse = 0.5f + 0.5f * sinf(gT * 3.0f);
        DrawGlow(340, 90, 260.0f, Color{ 255, 30, 60, 255 }, 0.025f + 0.015f * pulse);
        if (sinf(gT * 13.0f) * sinf(gT * 7.3f) > 0.92f) {
            DrawRectangle(0, 0, ARENA_WIDTH, SCREEN_HEIGHT, Fade(WHITE, 0.07f));
        }
    } break;
    }
}

void DrawBackground(const LevelTheme& th, int wave, float warp) {
    DrawRectangleGradientV(-16, -16, ARENA_WIDTH + 32, SCREEN_HEIGHT + 32, th.bgTop, th.bgBottom);

    // Drifting nebula clouds
    for (int i = 0; i < 7; ++i) {
        float r = 90.0f + (i % 3) * 45.0f;
        float bx = fmodf(i * 173.0f + 80.0f, (float)ARENA_WIDTH) + sinf(gT * 0.15f + i) * 30.0f;
        float by = fmodf(i * 251.0f + gT * (5.0f + i), (float)SCREEN_HEIGHT + 300.0f) - 150.0f;
        Color c = MixColor(th.nebula, th.accent, (i % 2) * 0.6f);
        for (int k = 5; k >= 1; --k) {
            DrawCircle((int)bx, (int)by, r * k / 5.0f, Fade(c, 0.04f));
        }
    }

    DrawStars(th, warp);
    DrawLevelDecor(wave);
}

// ==========================================
// SPACESHIP (player)
// ==========================================
void DrawStarship() {
    float x = starship.rect.x;
    float y = starship.rect.y;
    float cx = x + 25.0f;

    float flick = 0.5f + 0.5f * sinf(gT * 40.0f);
    float flame = 10.0f + 7.0f * flick + 3.0f * sinf(gT * 67.0f);

    // Engine flames (drawn first so the ship covers their base)
    float engines[2] = { x + 20.0f, x + 30.0f };
    for (int e = 0; e < 2; ++e) {
        float ex = engines[e];
        DrawCircle((int)ex, (int)(y + 38), 7, Fade(ORANGE, 0.25f));
        Tri({ ex - 4.0f, y + 38.0f }, { ex + 4.0f, y + 38.0f }, { ex, y + 38.0f + flame }, Color{ 255, 120, 20, 230 });
        Tri({ ex - 2.0f, y + 38.0f }, { ex + 2.0f, y + 38.0f }, { ex, y + 38.0f + flame * 0.6f }, Color{ 255, 240, 160, 255 });
    }

    // Wings
    Color wingLight = { 60, 130, 220, 255 };
    Color wingDark = { 28, 68, 150, 255 };
    Tri({ x + 19, y + 14 }, { x - 2, y + 36 }, { x + 20, y + 32 }, wingLight);
    Tri({ x + 19, y + 22 }, { x + 6, y + 34 }, { x + 20, y + 32 }, wingDark);
    DrawLineEx({ x + 19, y + 14 }, { x - 2, y + 36 }, 2.0f, SKYBLUE);

    Tri({ x + 31, y + 14 }, { x + 52, y + 36 }, { x + 30, y + 32 }, wingLight);
    Tri({ x + 31, y + 22 }, { x + 44, y + 34 }, { x + 30, y + 32 }, wingDark);
    DrawLineEx({ x + 31, y + 14 }, { x + 52, y + 36 }, 2.0f, SKYBLUE);

    // Wing cannons
    Color gunTip = starship.spreadShot ? SKYBLUE : ORANGE;
    float gp = 0.5f + 0.5f * sinf(gT * 12.0f);
    DrawRectangle((int)x + 1, (int)y + 26, 4, 12, Color{ 170, 180, 195, 255 });
    DrawRectangle((int)x + 45, (int)y + 26, 4, 12, Color{ 170, 180, 195, 255 });
    DrawCircle((int)x + 3, (int)y + 25, 2.0f + (starship.spreadShot ? 1.5f * gp : 0.0f), gunTip);
    DrawCircle((int)x + 47, (int)y + 25, 2.0f + (starship.spreadShot ? 1.5f * gp : 0.0f), gunTip);

    // Engine nozzles
    DrawRectangle((int)x + 17, (int)y + 34, 6, 5, DARKGRAY);
    DrawRectangle((int)x + 27, (int)y + 34, 6, 5, DARKGRAY);

    // Fuselage (two tones for a 3D look)
    Vector2 N = { cx, y };
    Vector2 L1 = { x + 18, y + 26 }, L2 = { x + 20, y + 38 }, B = { cx, y + 38 };
    Vector2 R1 = { x + 32, y + 26 }, R2 = { x + 30, y + 38 };
    Tri(N, L1, L2, Color{ 205, 225, 245, 255 });
    Tri(N, L2, B, Color{ 205, 225, 245, 255 });
    Tri(N, R1, R2, Color{ 150, 180, 215, 255 });
    Tri(N, R2, B, Color{ 150, 180, 215, 255 });
    DrawLineEx(N, L1, 1.0f, Color{ 60, 90, 140, 255 });
    DrawLineEx(L1, L2, 1.0f, Color{ 60, 90, 140, 255 });
    DrawLineEx(N, R1, 1.0f, Color{ 60, 90, 140, 255 });
    DrawLineEx(R1, R2, 1.0f, Color{ 60, 90, 140, 255 });

    // Red nose tip
    Tri(N, { cx - 3.0f, y + 7.0f }, { cx + 3.0f, y + 7.0f }, Color{ 230, 60, 60, 255 });

    // Glowing cockpit
    DrawEllipse((int)cx, (int)(y + 18), 4.5f, 8.5f, Color{ 20, 40, 90, 255 });
    DrawEllipse((int)cx, (int)(y + 17), 3.0f, 6.5f, Color{ 80, 220, 255, 255 });
    DrawEllipse((int)(cx - 1), (int)(y + 14), 1.0f, 3.0f, Color{ 230, 250, 255, 255 });
}

// ==========================================
// ENEMY DRAWING
// ==========================================
void DrawAsteroid(const Hazard& h, const LevelTheme& th) {
    const int N = 9;
    Vector2 c = { h.rect.x + h.rect.width / 2.0f, h.rect.y + h.rect.height / 2.0f };
    float R = h.rect.width / 2.0f;
    float fl = h.flash / 5.0f;
    Color baseCol = MixColor(th.asteroidColor, WHITE, fl);

    Vector2 pts[N];
    for (int k = 0; k < N; ++k) {
        float ang = h.rot * DEG2RAD + k * 2.0f * PI / N;
        float rr = R * (0.72f + 0.28f * (0.5f + 0.5f * sinf(h.seed * 1.7f + k * 2.3f)));
        pts[k] = { c.x + cosf(ang) * rr, c.y + sinf(ang) * rr };
    }

    // Rock body: every triangle has its own brightness (light from top-left)
    for (int k = 0; k < N; ++k) {
        float mid = h.rot * DEG2RAD + (k + 0.5f) * 2.0f * PI / N;
        float d = cosf(mid) * -0.7f + sinf(mid) * -0.7f;
        Tri(c, pts[(k + 1) % N], pts[k], ShadeColor(baseCol, 0.75f + 0.4f * d));
    }
    for (int k = 0; k < N; ++k) {
        DrawLineV(pts[k], pts[(k + 1) % N], ShadeColor(baseCol, 0.5f));
    }

    // Craters (rotate with the rock)
    float a = (h.rot + h.seed) * DEG2RAD;
    DrawCircle((int)(c.x + cosf(a) * R * 0.38f), (int)(c.y + sinf(a) * R * 0.38f), R * 0.22f, ShadeColor(baseCol, 0.55f));
    DrawCircle((int)(c.x - cosf(a + 0.8f) * R * 0.45f), (int)(c.y - sinf(a + 0.8f) * R * 0.45f), R * 0.14f, ShadeColor(baseCol, 0.6f));
    DrawCircle((int)(c.x + cosf(a + 2.4f) * R * 0.2f), (int)(c.y + sinf(a + 2.4f) * R * 0.2f), R * 0.09f, ShadeColor(baseCol, 0.65f));
}

void DrawRaider(const Hazard& h, const LevelTheme& th) {
    float x = h.rect.x, y = h.rect.y, w = h.rect.width, hh = h.rect.height;
    float cx = x + w / 2.0f;
    float fl = h.flash / 5.0f;
    float flick = 0.5f + 0.5f * sinf(gT * 30.0f + h.seed);
    Color body = MixColor(th.raiderColor, WHITE, fl);
    Color wing = MixColor(ShadeColor(th.raiderColor, 0.6f), WHITE, fl);

    // Engine flame (it flies downward, so the engine is on top)
    Tri({ cx - 5, y + 6 }, { cx + 5, y + 6 }, { cx, y - 4.0f - 6.0f * flick }, Color{ 255, 150, 40, 230 });

    // Swept wings
    Tri({ cx - 6, y + 6 }, { x, y + 2 }, { x + 7, y + hh - 4 }, wing);
    Tri({ cx + 6, y + 6 }, { x + w, y + 2 }, { x + w - 7, y + hh - 4 }, wing);
    DrawLineEx({ cx - 6, y + 6 }, { x, y + 2 }, 2.0f, ShadeColor(body, 1.3f));
    DrawLineEx({ cx + 6, y + 6 }, { x + w, y + 2 }, 2.0f, ShadeColor(body, 1.3f));

    // Body + dark ridge
    Tri({ cx - 9, y + 4 }, { cx + 9, y + 4 }, { cx, y + hh }, body);
    Tri({ cx - 3, y + 6 }, { cx + 3, y + 6 }, { cx, y + hh - 8 }, ShadeColor(body, 0.6f));

    // Glowing alien eye
    DrawCircle((int)cx, (int)(y + 14), 5, Color{ 20, 10, 30, 255 });
    DrawCircle((int)cx, (int)(y + 14), 3, MixColor(RED, YELLOW, flick));

    // Wing guns
    DrawCircle((int)(x + 7), (int)(y + hh - 3), 2.5f, Fade(RED, 0.6f + 0.4f * flick));
    DrawCircle((int)(x + w - 7), (int)(y + hh - 3), 2.5f, Fade(RED, 0.6f + 0.4f * flick));
}

void DrawDrone(const Hazard& h) {
    Vector2 c = { h.rect.x + 14.0f, h.rect.y + 14.0f };
    float fl = h.flash / 5.0f;
    Color col = MixColor(LIME, WHITE, fl);
    float pulse = 0.5f + 0.5f * sinf(gT * 14.0f + h.seed);

    // Speed trail
    DrawRectangleGradientV((int)c.x - 3, (int)c.y - 46, 6, 34, Fade(col, 0.0f), Fade(col, 0.55f));

    // Glow
    DrawCircle((int)c.x, (int)c.y, 20, Fade(col, 0.15f));

    // Spinning blades
    for (int k = 0; k < 4; ++k) {
        float ang = gT * 9.0f + k * PI / 2.0f;
        Vector2 dir = { cosf(ang), sinf(ang) };
        Vector2 perp = { -dir.y, dir.x };
        Tri({ c.x + dir.x * 17.0f, c.y + dir.y * 17.0f },
            { c.x + perp.x * 5.0f, c.y + perp.y * 5.0f },
            { c.x - perp.x * 5.0f, c.y - perp.y * 5.0f }, ShadeColor(col, 0.7f));
    }

    // Core + eye
    DrawCircleV(c, 9, ShadeColor(col, 0.55f));
    DrawCircleV(c, 7, col);
    DrawCircleV(c, 4, Color{ 20, 20, 30, 255 });
    DrawCircleV(c, 2.5f + 1.5f * pulse, RED);
    DrawCircleLines((int)c.x, (int)c.y, 9, WHITE);
}

void DrawCruiser(const Hazard& h) {
    float x = h.rect.x, y = h.rect.y, hh = h.rect.height;
    float cx = x + 28.0f;
    float fl = h.flash / 5.0f;
    float flick = 0.5f + 0.5f * sinf(gT * 25.0f + h.seed);
    Color steel = MixColor(Color{ 78, 84, 102, 255 }, WHITE, fl);
    Color gold = MixColor(GOLD, WHITE, fl);
    Color goldD = ShadeColor(gold, 0.62f);

    // Engines
    float engs[2] = { x + 14.0f, x + 42.0f };
    for (int e = 0; e < 2; ++e) {
        Tri({ engs[e] - 4.0f, y + 2.0f }, { engs[e] + 4.0f, y + 2.0f }, { engs[e], y - 8.0f - 6.0f * flick }, Color{ 255, 140, 40, 230 });
    }

    // Armored side pods
    DrawRectangle((int)x, (int)y + 6, 16, 26, gold);
    DrawRectangle((int)x + 40, (int)y + 6, 16, 26, gold);
    Tri({ x, y + 32 }, { x + 16, y + 32 }, { x + 8, y + 42 }, goldD);
    Tri({ x + 40, y + 32 }, { x + 56, y + 32 }, { x + 48, y + 42 }, goldD);
    DrawRectangleLines((int)x, (int)y + 6, 16, 26, goldD);
    DrawRectangleLines((int)x + 40, (int)y + 6, 16, 26, goldD);

    // Main hull
    DrawRectangle((int)x + 14, (int)y + 2, 28, (int)hh - 12, steel);
    Tri({ x + 14, y + hh - 10 }, { x + 42, y + hh - 10 }, { cx, y + hh }, ShadeColor(steel, 0.8f));
    DrawRectangle((int)x + 14, (int)y + 8, 28, 3, goldD);
    DrawRectangle((int)x + 14, (int)y + 16, 28, 3, goldD);
    DrawRectangleLines((int)x + 14, (int)y + 2, 28, (int)hh - 12, ShadeColor(steel, 0.5f));

    // Turret + sensor light
    DrawCircle((int)cx, (int)y + 28, 6, DARKGRAY);
    DrawRectangle((int)cx - 2, (int)y + 28, 4, 14, LIGHTGRAY);
    DrawCircle((int)cx, (int)y + 22, 2.5f, MixColor(RED, ORANGE, flick));

    // HP bar
    DrawRectangle((int)x, (int)y - 8, 56, 5, DARKGRAY);
    DrawRectangle((int)x, (int)y - 8, (int)(56.0f * h.hp / h.maxHp), 5, RED);
}

void DrawBoss(const Hazard& h) {
    float x = h.rect.x, y = h.rect.y, w = h.rect.width;
    float cx = x + w / 2.0f;
    float cy = y + 38.0f;
    float fl = h.flash / 5.0f;
    bool angry = (h.hp * 100 < h.maxHp * 35);
    float pulse = 0.5f + 0.5f * sinf(gT * (angry ? 9.0f : 3.0f));
    Color hullD = MixColor(Color{ 50, 16, 44, 255 }, WHITE, fl);
    Color hullL = MixColor(Color{ 120, 36, 70, 255 }, WHITE, fl);
    Color accent = angry ? RED : Color{ 255, 170, 40, 255 };

    // Aura
    for (int k = 4; k >= 1; --k) {
        DrawEllipse((int)cx, (int)cy, 130.0f + k * 8.0f, 48.0f + k * 6.0f, Fade(accent, 0.05f + 0.025f * pulse));
    }

    // Under-cannons
    float pods[3] = { cx - 80.0f, cx, cx + 80.0f };
    for (int k = 0; k < 3; ++k) {
        DrawRectangle((int)pods[k] - 8, (int)y + 52, 16, 20, DARKGRAY);
        DrawRectangleLines((int)pods[k] - 8, (int)y + 52, 16, 20, GRAY);
        DrawCircle((int)pods[k], (int)y + 74, 4.0f + 3.0f * pulse, Fade(accent, 0.8f));
    }

    // Side blades
    Tri({ x - 14, y + 40 }, { x + 24, y + 22 }, { x + 24, y + 58 }, hullD);
    Tri({ x + w + 14, y + 40 }, { x + w - 24, y + 22 }, { x + w - 24, y + 58 }, hullD);

    // Saucer hull
    DrawEllipse((int)cx, (int)cy, 120.0f, 32.0f, hullD);
    DrawEllipse((int)cx, (int)cy - 4, 112.0f, 26.0f, hullL);
    DrawEllipse((int)cx, (int)cy - 8, 98.0f, 18.0f, MixColor(hullL, WHITE, 0.08f));
    DrawEllipseLines((int)cx, (int)cy, 120.0f, 32.0f, accent);

    // Rotating rim lights
    for (int k = 0; k < 12; ++k) {
        float ang = gT * (angry ? 3.0f : 1.5f) + k * 2.0f * PI / 12.0f;
        float lx = cx + cosf(ang) * 108.0f;
        float ly = cy + 4.0f + sinf(ang) * 24.0f;
        float blink = (k % 2 == 0) ? pulse : 1.0f - pulse;
        DrawCircle((int)lx, (int)ly, 2.5f, MixColor(accent, WHITE, blink));
    }

    // Glass dome with the alien eye
    DrawEllipse((int)cx, (int)y + 16, 42.0f, 24.0f, Color{ 40, 120, 110, 190 });
    DrawEllipseLines((int)cx, (int)y + 16, 42.0f, 24.0f, Fade(WHITE, 0.5f));
    DrawCircle((int)cx, (int)y + 20, 13, Color{ 20, 0, 10, 255 });
    DrawCircle((int)cx, (int)y + 20, 9.0f * (0.8f + 0.2f * pulse), angry ? RED : Color{ 120, 255, 170, 255 });
    DrawEllipse((int)cx, (int)y + 20, 2.0f, 7.0f, BLACK);

    // HP bar on the hull
    float ratio = (float)h.hp / (float)h.maxHp;
    DrawRectangle((int)x + 30, (int)y + 48, 180, 8, Fade(BLACK, 0.75f));
    DrawRectangle((int)x + 30, (int)y + 48, (int)(180.0f * ratio), 8, MixColor(RED, GREEN, ratio));
    DrawRectangleLines((int)x + 30, (int)y + 48, 180, 8, WHITE);
}

// ==========================================
// RENDERING FUNCTIONS
// ==========================================
void DrawTacticalHUD() {
    int hX = ARENA_WIDTH + 20;

    DrawRectangle(ARENA_WIDTH, 0, SCREEN_WIDTH - ARENA_WIDTH, SCREEN_HEIGHT, GetColor(0x11161dff));
    DrawLineEx({ (float)ARENA_WIDTH, 0 }, { (float)ARENA_WIDTH, (float)SCREEN_HEIGHT }, 3.0f, DARKGREEN);

    DrawText("COSMIC DEFENDER", hX, 25, 22, GREEN);
    DrawText("DEFENSE PROTOCOL", hX, 50, 14, GRAY);
    DrawLine(hX, 75, SCREEN_WIDTH - 20, 75, DARKGRAY);

    // Level status
    if (currentWave < BOSS_WAVE) {
        DrawText(TextFormat("LEVEL: %i / %i", currentWave, BOSS_WAVE), hX, 88, 18, WHITE);
    }
    else {
        DrawText("ALERT: MOTHERSHIP BOSS", hX, 88, 18, RED);
    }
    DrawText(themes[currentWave - 1].name, hX, 108, 14, themes[currentWave - 1].starColor);

    DrawText(TextFormat("TOTAL SCORE: %i PTS", scoreTotal), hX, 135, 18, YELLOW);

    // Next level target
    if (currentWave < BOSS_WAVE) {
        DrawText(TextFormat("NEXT LEVEL AT: %i", LEVEL_TARGET[currentWave - 1]), hX, 158, 13, GRAY);
    }

    // Shield Integrity Bar
    DrawText("SHIELD HULL:", hX, 185, 15, LIGHTGRAY);
    DrawRectangle(hX, 205, 220, 20, DARKGRAY);
    Color sColor = (starship.shields > 50) ? GREEN : (starship.shields > 25 ? ORANGE : RED);
    DrawRectangle(hX, 205, (int)(2.2f * starship.shields), 20, sColor);
    DrawRectangleLines(hX, 205, 220, 20, WHITE);
    DrawText(TextFormat("%i%%", starship.shields), hX + 230, 207, 15, WHITE);

    // Weapon Readout
    DrawText("PRIMARY BATTERY:", hX, 245, 15, LIGHTGRAY);
    if (starship.spreadShot) {
        DrawText("TWIN SPREAD LASER", hX, 265, 16, SKYBLUE);
    }
    else {
        DrawText("STANDARD BEAM", hX, 265, 16, WHITE);
    }

    // EMP Readout
    DrawText("EMP CHARGES:", hX, 300, 15, LIGHTGRAY);
    for (int i = 0; i < MAX_EMP; ++i) {
        if (i < starship.empCharges) {
            DrawRectangle(hX + (i * 35), 325, 26, 26, BLUE);
            DrawRectangleLines(hX + (i * 35), 325, 26, 26, SKYBLUE);
            DrawText("B", hX + (i * 35) + 8, 329, 16, WHITE);
        }
        else {
            DrawRectangleLines(hX + (i * 35), 325, 26, 26, DARKGRAY);
        }
    }

    // Legend & Controls
    DrawLine(hX, 370, SCREEN_WIDTH - 20, 370, DARKGRAY);
    DrawText("CONTROLS:", hX, 380, 15, LIGHTGRAY);
    DrawText("A / D or <- -> : Maneuver", hX, 403, 14, GRAY);
    DrawText("SPACE          : Fire Lasers", hX, 425, 14, GRAY);
    DrawText("B              : EMP Wipe", hX, 447, 14, GRAY);
    DrawText("P              : Pause Sector", hX, 469, 14, GRAY);
    DrawText("Q / ESC        : Abort Mission", hX, 491, 14, GRAY);

    DrawText("SALVAGE DROPS:", hX, 530, 15, LIGHTGRAY);
    DrawRectangle(hX, 555, 18, 18, GREEN);
    DrawText("S", hX + 4, 557, 14, BLACK);
    DrawText("Shield Recharge (+25%)", hX + 26, 557, 13, LIGHTGRAY);

    DrawRectangle(hX, 585, 18, 18, SKYBLUE);
    DrawText("W", hX + 3, 587, 14, BLACK);
    DrawText("Spread Shot Upgrade", hX + 26, 587, 13, LIGHTGRAY);

    DrawText("LEVEL UP = Bonus Pts + Shield + EMP", hX, 625, 12, GOLD);
}

void DrawPlayingSession() {
    LevelTheme& th = themes[currentWave - 1];

    // Warp effect + fade-in right after a level starts
    float warp = (levelBannerTimer > 120) ? (levelBannerTimer - 120) / 60.0f : 0.0f;

    // Screen shake camera (only for the arena, HUD stays still)
    Camera2D cam = { 0 };
    cam.zoom = 1.0f;
    if (shakeTimer > 0) {
        float power = (float)min(shakeTimer, 12) / 12.0f * 5.0f;
        cam.offset = { ((float)(rand() % 200) / 100.0f - 1.0f) * power, ((float)(rand() % 200) / 100.0f - 1.0f) * power };
    }
    BeginMode2D(cam);

    // Level Background (gradient, nebula, stars, planets, effects)
    DrawBackground(th, currentWave, warp);

    // Lasers (glowing)
    for (int i = 0; i < MAX_PROJECTILES; ++i) {
        if (lasers[i].active) {
            Color lc = starship.spreadShot ? SKYBLUE : YELLOW;
            Rectangle r = lasers[i].rect;
            DrawRectangleRounded({ r.x - 3, r.y - 3, r.width + 6, r.height + 6 }, 1.0f, 4, Fade(lc, 0.3f));
            DrawRectangleRounded(r, 1.0f, 4, lc);
            DrawRectangle((int)r.x + 2, (int)r.y + 3, 2, (int)r.height - 6, WHITE);
        }
    }

    // Drops (pulsing orbs)
    for (int i = 0; i < MAX_DROPS; ++i) {
        if (drops[i].active) {
            Color dCol = (drops[i].type == 1) ? GREEN : SKYBLUE;
            float pulse = 0.5f + 0.5f * sinf(gT * 6.0f + i);
            float cx = drops[i].rect.x + 12.0f, cy = drops[i].rect.y + 12.0f;
            DrawCircle((int)cx, (int)cy, 18.0f + 3.0f * pulse, Fade(dCol, 0.25f));
            DrawCircle((int)cx, (int)cy, 12, dCol);
            DrawCircleLines((int)cx, (int)cy, 12, WHITE);
            DrawText((drops[i].type == 1 ? "S" : "W"), (int)drops[i].rect.x + 6, (int)drops[i].rect.y + 4, 16, BLACK);
        }
    }

    // Hazards
    for (int i = 0; i < MAX_HAZARDS; ++i) {
        if (!hazards[i].active) continue;

        switch (hazards[i].type) {
        case 1: DrawAsteroid(hazards[i], th); break;
        case 2: DrawRaider(hazards[i], th); break;
        case 3: DrawBoss(hazards[i]); break;
        case 4: DrawDrone(hazards[i]); break;
        case 5: DrawCruiser(hazards[i]); break;
        }
    }

    // Starship Player
    DrawStarship();

    // Particles (explosions & sparks)
    DrawParticles();

    // EMP shockwave
    if (empTimer > 0) {
        float p = 1.0f - empTimer / 40.0f;
        float radius = p * 900.0f;
        DrawCircleLines((int)empX, (int)empY, radius, Fade(SKYBLUE, 1.0f - p));
        DrawCircleLines((int)empX, (int)empY, radius - 6.0f, Fade(WHITE, 0.7f * (1.0f - p)));
        DrawCircleLines((int)empX, (int)empY, radius - 14.0f, Fade(SKYBLUE, 0.5f * (1.0f - p)));
    }

    EndMode2D();

    // EMP screen flash
    if (empTimer > 30) {
        DrawRectangle(0, 0, ARENA_WIDTH, SCREEN_HEIGHT, Fade(SKYBLUE, (empTimer - 30) / 10.0f * 0.25f));
    }

    // Diagnostics Alert Banner
    if (diagTimer > 0) {
        DrawRectangle(100, 20, ARENA_WIDTH - 200, 35, Fade(BLACK, 0.7f));
        DrawRectangleLines(100, 20, ARENA_WIDTH - 200, 35, diagColor);
        int tw = MeasureText(diagMsg, 16);
        DrawText(diagMsg, ARENA_WIDTH / 2 - tw / 2, 28, 16, diagColor);
    }

    // Fade from black when a new level begins
    if (warp > 0.0f) {
        DrawRectangle(0, 0, ARENA_WIDTH, SCREEN_HEIGHT, Fade(BLACK, warp * 0.85f));
    }

    // Level Start Banner
    if (levelBannerTimer > 0) {
        const char* title = TextFormat("LEVEL %i: %s", currentWave, th.name);
        int tw = MeasureText(title, 32);
        DrawText(title, ARENA_WIDTH / 2 - tw / 2 + 2, SCREEN_HEIGHT / 2 - 78, 32, Fade(BLACK, 0.7f));
        DrawText(title, ARENA_WIDTH / 2 - tw / 2, SCREEN_HEIGHT / 2 - 80, 32, th.starColor);

        if (currentWave > 1) {
            const char* bonus = TextFormat("BONUS +%i PTS  |  SHIELD +20%%  |  EMP +1", 100 + (currentWave - 2) * 50);
            int bw = MeasureText(bonus, 18);
            DrawText(bonus, ARENA_WIDTH / 2 - bw / 2, SCREEN_HEIGHT / 2 - 40, 18, GOLD);
        }
    }

    // Tactical HUD
    DrawTacticalHUD();

    // Pause Screen Overlay
    if (isPaused) {
        DrawRectangle(0, 0, ARENA_WIDTH, SCREEN_HEIGHT, Fade(BLACK, 0.65f));
        DrawTextCentered("TACTICAL FREEZE", ARENA_WIDTH / 2, SCREEN_HEIGHT / 2 - 30, 28, YELLOW);
        DrawTextCentered("Press 'P' to resume defense session", ARENA_WIDTH / 2, SCREEN_HEIGHT / 2 + 10, 16, LIGHTGRAY);
    }
}

// ==========================================
// SUB-SCREENS (MENUS & LEADERBOARD)
// ==========================================
void DrawMainMenu() {
    DrawText("COSMIC DEFENDER", SCREEN_WIDTH / 2 - MeasureText("COSMIC DEFENDER", 40) / 2, 100, 40, GREEN);
    DrawText("Orbital Defense System - Fall 2026", SCREEN_WIDTH / 2 - MeasureText("Orbital Defense System - Fall 2026", 16) / 2, 155, 16, GRAY);

    int mY = 240;
    DrawRectangle(SCREEN_WIDTH / 2 - 180, mY, 360, 50, DARKBLUE);
    DrawRectangleLines(SCREEN_WIDTH / 2 - 180, mY, 360, 50, SKYBLUE);
    DrawText("[1] Launch Mission", SCREEN_WIDTH / 2 - MeasureText("[1] Launch Mission", 20) / 2, mY + 15, 20, WHITE);

    mY += 75;
    DrawRectangle(SCREEN_WIDTH / 2 - 180, mY, 360, 50, DARKBLUE);
    DrawRectangleLines(SCREEN_WIDTH / 2 - 180, mY, 360, 50, SKYBLUE);
    DrawText("[2] Tactical Briefing", SCREEN_WIDTH / 2 - MeasureText("[2] Tactical Briefing", 20) / 2, mY + 15, 20, WHITE);

    mY += 75;
    DrawRectangle(SCREEN_WIDTH / 2 - 180, mY, 360, 50, DARKBLUE);
    DrawRectangleLines(SCREEN_WIDTH / 2 - 180, mY, 360, 50, SKYBLUE);
    DrawText("[3] Hall of Fame", SCREEN_WIDTH / 2 - MeasureText("[3] Hall of Fame", 20) / 2, mY + 15, 20, WHITE);

    mY += 75;
    DrawRectangle(SCREEN_WIDTH / 2 - 180, mY, 360, 50, DARKBLUE);
    DrawRectangleLines(SCREEN_WIDTH / 2 - 180, mY, 360, 50, SKYBLUE);
    DrawText("[4] Power Down (Exit)", SCREEN_WIDTH / 2 - MeasureText("[4] Power Down (Exit)", 20) / 2, mY + 15, 20, WHITE);

    if (IsKeyPressed(KEY_ONE)) {
        InitWave(1);
        currentState = STATE_PLAYING;
    }
    else if (IsKeyPressed(KEY_TWO)) {
        currentState = STATE_INSTRUCTIONS;
    }
    else if (IsKeyPressed(KEY_THREE)) {
        currentState = STATE_LEADERBOARD;
    }
    else if (IsKeyPressed(KEY_FOUR)) {
        CloseWindow();
        exit(0);
    }
}

void DrawInstructions() {
    DrawText("TACTICAL BRIEFING", SCREEN_WIDTH / 2 - MeasureText("TACTICAL BRIEFING", 32) / 2, 50, 32, GREEN);

    int textY = 120;
    DrawText("MISSION OUTLINE:", 200, textY, 20, YELLOW);
    textY += 32;
    DrawText("- Levels 1 to 4: Survive 4 different sectors, each with new enemies.", 220, textY, 17, LIGHTGRAY);
    textY += 28;
    DrawText("- Level 3+: Fast Drones appear. Level 4+: Heavy Cruisers appear.", 220, textY, 17, LIGHTGRAY);
    textY += 28;
    DrawText("- Level 5: Eliminate the incoming Mothership flagship.", 220, textY, 17, LIGHTGRAY);

    textY += 45;
    DrawText("LEVEL UP BONUS:", 200, textY, 20, YELLOW);
    textY += 32;
    DrawText("- Bonus score + 20% shield + 1 extra EMP charge (max 3).", 220, textY, 17, LIGHTGRAY);

    textY += 45;
    DrawText("EQUIPMENT & SALVAGE:", 200, textY, 20, YELLOW);
    textY += 32;
    DrawText("- [S] Shield Canister: Restores 25% hull integrity.", 220, textY, 17, LIGHTGRAY);
    textY += 28;
    DrawText("- [W] Spread Battery: Equips dual-laser spread fire.", 220, textY, 17, LIGHTGRAY);
    textY += 28;
    DrawText("- [B] EMP Bomb: Clears all small enemies on screen.", 220, textY, 17, LIGHTGRAY);

    DrawTextCentered("Press [BACKSPACE] or [ESC] to return to terminal", SCREEN_WIDTH / 2, 620, 16, GRAY);
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_ESCAPE)) currentState = STATE_MENU;
}

void DrawLeaderboard() {
    DrawText("TOP 5 DEFENDERS", SCREEN_WIDTH / 2 - MeasureText("TOP 5 DEFENDERS", 32) / 2, 80, 32, GREEN);
    DrawLine(200, 130, 800, 130, DARKGRAY);

    DrawText("RANK", 250, 150, 20, LIGHTGRAY);
    DrawText("PILOT", 470, 150, 20, LIGHTGRAY);
    DrawText("SCORE", 680, 150, 20, LIGHTGRAY);

    for (int i = 0; i < LEADERBOARD_CAPACITY; ++i) {
        DrawText(TextFormat("#%i", i + 1), 260, 200 + i * 45, 18, YELLOW);
        DrawText(leaderboard[i].initials, 480, 200 + i * 45, 18, WHITE);
        DrawText(TextFormat("%i PTS", leaderboard[i].score), 680, 200 + i * 45, 18, GREEN);
    }

    DrawTextCentered("Press [BACKSPACE] or [ESC] to return to terminal", SCREEN_WIDTH / 2, 550, 16, GRAY);
    if (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressed(KEY_ESCAPE)) currentState = STATE_MENU;
}

void HandleEndGameScreen(bool isVictory) {
    DrawTextCentered(isVictory ? "MISSION ACCOMPLISHED!" : "DEFENSE GRID COLLAPSED!",
        SCREEN_WIDTH / 2, 120, 32, isVictory ? GREEN : RED);
    DrawTextCentered(TextFormat("FINAL SCORE: %i PTS", scoreTotal), SCREEN_WIDTH / 2, 180, 22, YELLOW);

    DrawTextCentered("Enter 3-Letter Pilot Initials:", SCREEN_WIDTH / 2, 260, 18, LIGHTGRAY);

    // Initial input reader
    int key = GetCharPressed();
    while (key > 0) {
        if ((key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z')) {
            if (letterCount < 3) {
                inputInitials[letterCount] = (char)toupper(key);
                letterCount++;
                inputInitials[letterCount] = '\0';
            }
        }
        key = GetCharPressed();
    }

    if (IsKeyPressed(KEY_BACKSPACE) && letterCount > 0) {
        letterCount--;
        inputInitials[letterCount] = '\0';
    }

    DrawRectangle(SCREEN_WIDTH / 2 - 60, 305, 120, 45, DARKGRAY);
    DrawRectangleLines(SCREEN_WIDTH / 2 - 60, 305, 120, 45, WHITE);
    DrawTextCentered(inputInitials, SCREEN_WIDTH / 2, 316, 24, WHITE);

    DrawTextCentered("Press [ENTER] to Record Score", SCREEN_WIDTH / 2, 380, 16, GRAY);

    if (IsKeyPressed(KEY_ENTER) && letterCount > 0) {
        InsertScore(scoreTotal, inputInitials);
        currentState = STATE_LEADERBOARD;
    }
}

// ==========================================
// MAIN FUNCTION
// ==========================================
int main() {
    srand((unsigned)time(0));
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Cosmic Defender - Space Shooter");
    SetTargetFPS(60);
    LoadGameFont();

    InitGameAudio();
    InitStars();
    LoadLeaderboard();

    while (!WindowShouldClose()) {
        float dt = GetFrameTime();
        gT = (float)GetTime();

        // State Machine Updates
        if (currentState == STATE_PLAYING) {
            UpdatePlayingSession(dt);
        }

        // State Machine Drawing
        BeginDrawing();
        ClearBackground(GetColor(0x0a0c10ff));

        switch (currentState) {
        case STATE_MENU:
            DrawMainMenu();
            break;
        case STATE_PLAYING:
            DrawPlayingSession();
            break;
        case STATE_INSTRUCTIONS:
            DrawInstructions();
            break;
        case STATE_LEADERBOARD:
            DrawLeaderboard();
            break;
        case STATE_GAMEOVER:
            HandleEndGameScreen(false);
            break;
        case STATE_VICTORY:
            HandleEndGameScreen(true);
            break;
        }

        EndDrawing();
    }

    if (gFontLoaded) UnloadFont(gFont);
    CloseGameAudio();
    CloseWindow();
    return 0;
}