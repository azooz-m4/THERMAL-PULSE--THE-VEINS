#include "raylib.h"
#include <vector>
#include <deque>
#include <cmath>
#include <algorithm>

// --- Constants ---
const int SCREEN_WIDTH = 800;
const int SCREEN_HEIGHT = 450;
const float TUNNEL_SEGMENT_WIDTH = 40.0f;
const float BASE_TUNNEL_GAP = 280.0f;
const float BOSS_TRIGGER_SCORE = 1000.0f;

enum GameState { LOGO, MENU, PLAYING, GAME_OVER, STORY, ABOUT };

struct TunnelSegment {
    float x;
    float topY;
    float bottomY;
    bool isBossZone;
};

struct Entity {
    Vector2 pos;
    bool active;
    bool isBooster;
};

struct Particle {
    Vector2 pos, vel;
    float life, size;
    Color color;
};

struct TrailParticle {
    Vector2 pos;
    float life;
    Color color;
};

class Game {
public:
    GameState state;
    Vector2 dronePos;
    float droneVel, score, powerUpTimer, invincibilityTimer;
    int lives;

    bool isBossActive;
    int bossSegmentsCount;
    float currentScrollSpeed;
    float difficultyTimer;

    std::deque<TunnelSegment> tunnel;
    std::vector<Entity> objects;
    float lastTunnelY;

    std::vector<Particle> particles;
    std::deque<TrailParticle> trail;
    float glowPulse, screenShake;

    // Logo and Menu variables
    float logoTimer;
    float heatLevel;
    float heatDecayRate;
    float lastHeatSinkTime;
    int heatSinkCount;

    Sound pulseSound, hitSound, collectSound;
    Music backgroundMusic;

    Game() {
        InitAudioDevice(); // Init FIRST

        pulseSound = LoadSound("resources/pulse.wav");
        hitSound = LoadSound("resources/hit.wav");
        collectSound = LoadSound("resources/collect.wav");
        backgroundMusic = LoadMusicStream("resources/tempo.wav");

        SetMusicVolume(backgroundMusic, 0.4f);

        // Set window icon
        // Create a simple 32x32 icon programmatically
        Image icon = GenImageColor(32, 32, WHITE);
        ImageClearBackground(&icon, BLANK);

        // Draw a simple drone/thermal icon
        // Main body - circle
        ImageDrawCircle(&icon, 16, 16, 12, SKYBLUE);
        ImageDrawCircleLines(&icon, 16, 16, 14, WHITE);

        // Core - smaller circle
        ImageDrawCircle(&icon, 16, 16, 6, ORANGE);
        ImageDrawCircleLines(&icon, 16, 16, 8, WHITE);

        // Heat indicators - small circles
        ImageDrawCircle(&icon, 8, 8, 3, RED);
        ImageDrawCircle(&icon, 24, 8, 3, RED);
        ImageDrawCircle(&icon, 8, 24, 3, RED);
        ImageDrawCircle(&icon, 24, 24, 3, RED);

        // Save the generated icon
        ExportImage(icon, "resources/icon.png");
        UnloadImage(icon);

        // Load the saved icon for the window
        icon = LoadImage("resources/icon.png");
        if (icon.data != NULL) {
            SetWindowIcon(icon);
            UnloadImage(icon);
            TraceLog(LOG_INFO, "Icon created and loaded successfully");
        }
        else {
            TraceLog(LOG_WARNING, "Failed to load generated icon");
        }

        state = LOGO;
        logoTimer = 0.0f;
        ResetGame();
    }

    ~Game() {
        UnloadSound(pulseSound);
        UnloadSound(hitSound);
        UnloadSound(collectSound);
        if (backgroundMusic.stream.buffer != NULL) UnloadMusicStream(backgroundMusic);
        CloseAudioDevice();
    }

    void ResetGame() {
        dronePos = { 150.0f, SCREEN_HEIGHT / 2.0f };
        droneVel = 0.0f;
        score = 0.0f;
        lives = 3;
        powerUpTimer = 0.0f;
        invincibilityTimer = 0.0f;
        lastTunnelY = SCREEN_HEIGHT / 2.0f;
        currentScrollSpeed = 200.0f;
        difficultyTimer = 0.0f;
        isBossActive = false;
        bossSegmentsCount = 0;

        // Initialize Heat Sink mechanic
        heatLevel = 0.0f;
        heatDecayRate = 5.0f; // Heat increases over time
        lastHeatSinkTime = 0.0f;
        heatSinkCount = 0;

        // Initialize Logo timer
        logoTimer = 0.0f;

        tunnel.clear();
        objects.clear();
        particles.clear();
        trail.clear();

        for (int i = 0; i < (int)(SCREEN_WIDTH / TUNNEL_SEGMENT_WIDTH) + 2; i++) {
            AddSegment(i * TUNNEL_SEGMENT_WIDTH);
        }

        // Use the buffer check instead of IsMusicReady
        if (backgroundMusic.stream.buffer != NULL) PlayMusicStream(backgroundMusic);
    }

    void AddSegment(float xPos) {
        float gap = BASE_TUNNEL_GAP;
        if (isBossActive) {
            gap = BASE_TUNNEL_GAP * 0.45f;
            bossSegmentsCount++;
            if (bossSegmentsCount > 60) {
                isBossActive = false;
                bossSegmentsCount = 0;
            }
        }
        else if ((int)score > 0 && (int)score % (int)BOSS_TRIGGER_SCORE == 0) {
            isBossActive = true;
            bossSegmentsCount = 0;
            screenShake = 0.8f;
        }

        float variation = (float)GetRandomValue(-35, 35);
        float newY = lastTunnelY + variation;

        if (newY < 120.0f) newY = 120.0f;
        if (newY > (float)SCREEN_HEIGHT - 120.0f) newY = (float)SCREEN_HEIGHT - 120.0f;

        lastTunnelY = newY;
        tunnel.push_back({ xPos, newY - gap / 2.0f, newY + gap / 2.0f, isBossActive });

        // Add Heat Sink objects periodically
        float time = GetTime();
        if ((int)time % 3 == 0) { // Every 3 seconds
            lastHeatSinkTime = 0.0f;
            objects.push_back({ {xPos + 20.0f, newY + (float)GetRandomValue(-40, 40)}, false, false });
        }

        if (GetRandomValue(0, 10) > 7) {
            objects.push_back({ {xPos + 20.0f, newY + (float)GetRandomValue(-30, 30)}, true, (GetRandomValue(0,10) > 8) });
        }
    }

    void Update(float dt) {
        if (backgroundMusic.stream.buffer != NULL) UpdateMusicStream(backgroundMusic);

        glowPulse += dt * 4.0f;
        if (screenShake > 0) screenShake -= dt * 2.0f;

        UpdateTrail(dt);
        UpdateParticles(dt);

        // Debug output
        if (state == LOGO) {
            TraceLog(LOG_INFO, "Logo state active, timer: %f", logoTimer);
        }

        if (state == LOGO) {
            logoTimer += dt;
            if (logoTimer > 2.0f) {
                state = MENU;
            }
        }
        else if (state == PLAYING) {
            UpdateGameplay(dt);
        }
        else {
            if (IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                if (state == MENU || state == GAME_OVER) {
                    ResetGame();
                    state = PLAYING;
                }
            }
            if (state == MENU) {
                if (IsKeyPressed(KEY_S)) {
                    state = STORY;
                }
                if (IsKeyPressed(KEY_A)) {
                    state = ABOUT;
                }
            }
            else if (IsKeyPressed(KEY_ESCAPE)) {
                state = MENU;
            }
        }
    }

    void UpdateGameplay(float dt) {
        difficultyTimer += dt;
        if (difficultyTimer > 15.0f) {
            currentScrollSpeed += 15.0f;
            difficultyTimer = 0.0f;
        }

        // Update Heat Sink mechanic
        heatLevel += heatDecayRate * dt;
        if (heatLevel > 100.0f) heatLevel = 100.0f; // Cap at 100%

        // Check for Heat Sink collection
        for (auto& obj : objects) {
            if (!obj.active && !obj.isBooster) {
                float dist = sqrtf((dronePos.x - obj.pos.x) * (dronePos.x - obj.pos.x) + (dronePos.y - obj.pos.y) * (dronePos.y - obj.pos.y));
                if (dist < 15.0f) {
                    obj.active = true;
                    heatLevel = 0.0f;
                    heatSinkCount++;
                    screenShake = 0.2f;
                    PlaySound(collectSound);

                    // Create cooling effect particles
                    for (int i = 0; i < 20; i++) {
                        particles.push_back({ obj.pos, {(float)GetRandomValue(-100, 100), (float)GetRandomValue(-100, 100)}, 1.0f, (float)GetRandomValue(3, 6), SKYBLUE });
                    }
                }
            }
        }

        if (IsKeyPressed(KEY_SPACE) || IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
            droneVel = -280.0f;
            PlaySound(pulseSound);
        }

        droneVel += 15.0f;
        dronePos.y += droneVel * dt;

        if (powerUpTimer > 0) powerUpTimer -= dt;
        if (invincibilityTimer > 0) invincibilityTimer -= dt;

        for (auto& seg : tunnel) seg.x -= currentScrollSpeed * dt;
        for (auto& obj : objects) obj.pos.x -= currentScrollSpeed * dt;

        if (tunnel.front().x < -TUNNEL_SEGMENT_WIDTH) {
            tunnel.pop_front();
            AddSegment(tunnel.back().x + TUNNEL_SEGMENT_WIDTH);
            score += 10;
        }
        CheckCollisions();
    }

    void CheckCollisions() {
        for (const auto& seg : tunnel) {
            if (dronePos.x >= seg.x && dronePos.x <= seg.x + TUNNEL_SEGMENT_WIDTH) {
                if (dronePos.y - 10 < seg.topY || dronePos.y + 10 > seg.bottomY) {
                    if (invincibilityTimer <= 0) {
                        lives--;
                        invincibilityTimer = 2.0f;
                        screenShake = 0.5f;
                        PlaySound(hitSound);
                        if (lives <= 0) state = GAME_OVER;
                    }
                }
            }
        }

        for (auto& obj : objects) {
            if (obj.active && CheckCollisionCircles(dronePos, 12, obj.pos, 8)) {
                obj.active = false;
                PlaySound(collectSound);
                if (obj.isBooster) powerUpTimer = 6.0f;
                else score += 50;
            }
        }
    }

    void UpdateTrail(float dt) {
        if (state == PLAYING) trail.push_back({ dronePos, 0.5f, (powerUpTimer > 0 ? SKYBLUE : ORANGE) });
        for (auto& t : trail) {
            t.life -= dt;
            t.pos.x -= currentScrollSpeed * 0.4f * dt;
        }
        while (!trail.empty() && trail.front().life <= 0) trail.pop_front();
    }

    void UpdateParticles(float dt) {
        for (auto& p : particles) {
            p.pos.x += p.vel.x * dt;
            p.pos.y += p.vel.y * dt;
            p.life -= dt;
        }
        particles.erase(std::remove_if(particles.begin(), particles.end(), [](const Particle& p) { return p.life <= 0; }), particles.end());
    }

    void Draw() {
        BeginDrawing();
        ClearBackground(GetColor(0x050508FF));

        // Screen Shake Logic
        if (screenShake > 0) {
            Vector2 offset = { (float)GetRandomValue(-5, 5), (float)GetRandomValue(-5, 5) };
            BeginMode2D({ offset, {0,0}, 0, 1.0f });
        }

        if (state == LOGO) {
            // Draw Logo Screen
            ClearBackground(BLACK);

            // Animated logo with better visibility
            float logoScale = 1.0f + sinf(logoTimer * 3.0f) * 0.3f;
            float logoAlpha = fminf(logoTimer * 3.0f, 1.0f);

            // Background effect
            for (int i = 0; i < 5; i++) {
                DrawRectangle(0, i * 90, SCREEN_WIDTH, 10, Fade(DARKBLUE, 0.1f));
            }

            // Main title with glow effect
            DrawText("THERMAL PULSE", SCREEN_WIDTH / 2 - 120, 120, 50, Fade(SKYBLUE, logoAlpha));
            DrawText("NEON FROST", SCREEN_WIDTH / 2 - 80, 140, 35, Fade(WHITE, logoAlpha));

            // Subtitle with pulsing
            if (logoTimer > 0.5f) {
                float pulse = (sinf(logoTimer * 4.0f) + 1.0f) * 0.5f;
                DrawText("Press SPACE to continue", SCREEN_WIDTH / 2 - 100, 220, 18, Fade(YELLOW, logoAlpha * pulse));
            }

            // Debug border
            DrawRectangleLines(10, 10, SCREEN_WIDTH - 20, SCREEN_HEIGHT - 20, Fade(GREEN, logoAlpha));
        }
        else if (state == PLAYING) {
            // Draw Tunnel
            for (size_t i = 0; i < tunnel.size() - 1; i++) {
                Color pipeColor = isBossActive ? MAGENTA : (powerUpTimer > 0 ? SKYBLUE : DARKGREEN);
                if (isBossActive) pipeColor = Fade(MAGENTA, 0.7f + (float)sin(glowPulse) * 0.3f);

                DrawRectangle((int)tunnel[i].x, 0, (int)TUNNEL_SEGMENT_WIDTH + 1, (int)tunnel[i].topY, DARKGRAY);
                DrawRectangle((int)tunnel[i].x, (int)tunnel[i].bottomY, (int)TUNNEL_SEGMENT_WIDTH + 1, SCREEN_HEIGHT, DARKGRAY);
                DrawLineEx({ tunnel[i].x, tunnel[i].topY }, { tunnel[i + 1].x, tunnel[i + 1].topY }, 3.0f, pipeColor);
                DrawLineEx({ tunnel[i].x, tunnel[i].bottomY }, { tunnel[i + 1].x, tunnel[i + 1].bottomY }, 3.0f, pipeColor);
            }

            for (auto& t : trail) DrawCircleV(t.pos, t.life * 10, Fade(t.color, t.life));
            for (auto& p : particles) DrawCircleV(p.pos, p.size, Fade(p.color, p.life));

            // Draw Heat Sink objects
            for (auto& obj : objects) {
                if (!obj.active && !obj.isBooster) {
                    // Draw as cold air pocket
                    DrawCircleGradient((int)obj.pos.x, (int)obj.pos.y, 12, SKYBLUE, WHITE);
                    DrawCircleLines((int)obj.pos.x, (int)obj.pos.y, 14, Fade(SKYBLUE, 0.5f));
                    // Draw collection radius when player is near
                    float dist = sqrtf((dronePos.x - obj.pos.x) * (dronePos.x - obj.pos.x) + (dronePos.y - obj.pos.y) * (dronePos.y - obj.pos.y));
                    if (dist < 15.0f) {
                        DrawCircleLines((int)obj.pos.x, (int)obj.pos.y, (int)(15.0f - dist), Fade(WHITE, 0.3f));
                    }
                }
            }

            for (auto& obj : objects) if (obj.active && obj.isBooster) DrawCircleGradient((int)obj.pos.x, (int)obj.pos.y, 8, obj.isBooster ? SKYBLUE : GOLD, BLACK);

            // Player
            if (invincibilityTimer <= 0 || (int)(invincibilityTimer * 10) % 2 == 0) {
                DrawCircleGradient((int)dronePos.x, (int)dronePos.y, 15, (powerUpTimer > 0 ? SKYBLUE : ORANGE), BLACK);
                DrawCircleLines((int)dronePos.x, (int)dronePos.y, 16, WHITE);
            }

            // UI Elements
            DrawText(TextFormat("SCORE: %d", (int)score), 20, 20, 20, GREEN);
            DrawText(TextFormat("LIVES: %d", lives), 20, 50, 20, RED);

            // Heat Sink UI
            DrawText(TextFormat("HEAT: %d%%", (int)heatLevel), 20, 80, 15, ORANGE);
            DrawRectangle(20, 100, 100, 10, DARKGRAY);
            DrawRectangle(20, 100, (int)(heatLevel), 10, (heatLevel > 80.0f) ? RED : ORANGE);
            DrawRectangleLines(20, 100, 100, 10, WHITE);
            DrawText(TextFormat("SINKS: %d", heatSinkCount), 20, 120, 15, SKYBLUE);

            if (powerUpTimer > 0) {
                DrawText("POWER-UP ACTIVE", 20, 145, 15, SKYBLUE);
                float barWidth = (powerUpTimer / 6.0f) * 100.0f;
                DrawRectangle(20, 165, (int)barWidth, 6, SKYBLUE);
                DrawRectangleLines(20, 165, 100, 6, WHITE);
            }

            if (isBossActive) {
                DrawText("BOSS ZONE", SCREEN_WIDTH / 2 - 60, 20, 25, MAGENTA);
            }

        }
        else if (state == MENU) {
            DrawText("THERMAL PULSE: THE VEINS", SCREEN_WIDTH / 2 - 180, 100, 25, SKYBLUE);
            DrawText("PRESS SPACE TO START", SCREEN_WIDTH / 2 - 130, 200, 20, YELLOW);
            DrawText("S for Story | A for About", SCREEN_WIDTH / 2 - 110, 240, 15, GRAY);
        }
        else if (state == STORY) {
            DrawText("MISSION BRIEFING", SCREEN_WIDTH / 2 - 100, 50, 25, WHITE);
            DrawText("Restore the cooling core by gathering orbs.\nCollect heat sinks to prevent overheating.", 100, 150, 18, WHITE);
            DrawText("ESC to Menu", 20, 400, 15, GRAY);
        }
        else if (state == ABOUT) {
            DrawText("ABOUT", SCREEN_WIDTH / 2 - 40, 50, 25, WHITE);
            DrawText("A high-speed navigation drone simulator.\nBuilt with Raylib 5.5", 150, 150, 18, GRAY);
            DrawText("ESC to Menu", 20, 400, 15, GRAY);
        }
        else if (state == GAME_OVER) {
            DrawText("SYSTEM FAILURE", SCREEN_WIDTH / 2 - 120, 150, 30, RED);
            DrawText(TextFormat("FINAL STABILITY: %d", (int)score), SCREEN_WIDTH / 2 - 110, 200, 20, WHITE);
            DrawText("SPACE TO RESTART", SCREEN_WIDTH / 2 - 100, 300, 20, YELLOW);
        }

        if (screenShake > 0) EndMode2D();
        EndDrawing();
    }
};

int main() {
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Thermal Pulse: Neon Frost");
    SetTargetFPS(60);
    Game game;
    while (!WindowShouldClose()) {
        game.Update(GetFrameTime());
        game.Draw();
    }
    return 0;
}