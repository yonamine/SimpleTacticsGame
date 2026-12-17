#include <SDL3/SDL.h>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#else
#include <fmt/core.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <numbers>
#include <random>
#include <string>
#include <unordered_map>

namespace {

constexpr int kFrameSize = 16;
constexpr int kFramesPerDir = 4;
constexpr float kSpriteScale = 4.5f;
constexpr float kSpriteDrawSize = static_cast<float>(kFrameSize) * kSpriteScale;

// Isometric arena settings (in logical grid units)
constexpr int kGridSize = 8;
constexpr float kHalfGrid = static_cast<float>(kGridSize) * 0.5f;
constexpr float kWorldScale = 59.4f;
constexpr float kTileThickness = 18.0f;

constexpr float kWorldSpeed = 3.2f;
constexpr float kKnightRadius = 0.35f;
constexpr float kMouseRadius = 0.35f;
constexpr float kAnimFps = 8.0f;
constexpr float kMouseCooldownSeconds = 0.10f;

constexpr float kDegToRad = std::numbers::pi_v<float> / 180.0f;
constexpr float kPitchAnglesDeg[3] = {15.0f, 30.0f, 75.0f};

// Gamepad analog stick deadzone thresholds
constexpr Sint16 kStickTrigger = 18000;
constexpr Sint16 kStickRelease = 10000;

enum class Direction : int {
    Down = 0,
    Up = 1,
    Left = 2,
    Right = 3,
};

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;
};

struct Camera {
    float centerX = 480.0f;
    float centerY = 320.0f;
    float yawRad = 0.0f;
    float pitchRad = 30.0f * kDegToRad;

    Vec2 worldToScreen(float wx, float wy) const {
        const float rx = wx - kHalfGrid;
        const float ry = wy - kHalfGrid;
        const float angle = (45.0f * kDegToRad) + yawRad;
        const float cosA = std::cos(angle);
        const float sinA = std::sin(angle);

        const float camX = rx * cosA - ry * sinA;
        const float camZ = rx * sinA + ry * cosA;

        return Vec2{
            centerX + camX * kWorldScale,
            centerY + camZ * kWorldScale * std::sin(pitchRad)
        };
    }

    Vec2 screenToWorld(float sx, float sy) const {
        const float sinP = std::max(0.1f, std::sin(pitchRad));
        const float camX = (sx - centerX) / kWorldScale;
        const float camZ = (sy - centerY) / (kWorldScale * sinP);

        const float angle = (45.0f * kDegToRad) + yawRad;
        const float cosA = std::cos(angle);
        const float sinA = std::sin(angle);

        const float rx = camX * cosA + camZ * sinA;
        const float ry = -camX * sinA + camZ * cosA;
        return Vec2{rx + kHalfGrid, ry + kHalfGrid};
    }

    Vec2 worldVelocityToScreen(float vx, float vy) const {
        const float angle = (45.0f * kDegToRad) + yawRad;
        const float cosA = std::cos(angle);
        const float sinA = std::sin(angle);

        const float camVx = vx * cosA - vy * sinA;
        const float camVz = vx * sinA + vy * cosA;

        return Vec2{
            camVx * kWorldScale,
            camVz * kWorldScale * std::sin(pitchRad)
        };
    }
};

void logError(const char* prefix, const char* detail) {
#ifdef __EMSCRIPTEN__
    SDL_Log("%s: %s", prefix, detail);
#else
    fmt::println(stderr, "{}: {}", prefix, detail);
#endif
}

Direction directionFromScreenVelocity(float svx, float svy) {
    if (std::abs(svx) >= std::abs(svy)) {
        return (svx >= 0.0f) ? Direction::Right : Direction::Left;
    }
    return (svy >= 0.0f) ? Direction::Down : Direction::Up;
}

SDL_Color randomBrightColor(std::mt19937& rng) {
    std::uniform_real_distribution<float> hueDist(0.0f, 360.0f);
    const float h = hueDist(rng);
    const float s = 0.55f;
    const float v = 1.0f;

    const float c = v * s;
    const float x = c * (1.0f - std::abs(std::fmod(h / 60.0f, 2.0f) - 1.0f));
    const float m = v - c;

    float r = 0.0f;
    float g = 0.0f;
    float b = 0.0f;

    if (h < 60.0f) {
        r = c; g = x; b = 0.0f;
    } else if (h < 120.0f) {
        r = x; g = c; b = 0.0f;
    } else if (h < 180.0f) {
        r = 0.0f; g = c; b = x;
    } else if (h < 240.0f) {
        r = 0.0f; g = x; b = c;
    } else if (h < 300.0f) {
        r = x; g = 0.0f; b = c;
    } else {
        r = c; g = 0.0f; b = x;
    }

    return SDL_Color{
        static_cast<Uint8>((r + m) * 255.0f),
        static_cast<Uint8>((g + m) * 255.0f),
        static_cast<Uint8>((b + m) * 255.0f),
        255
    };
}

void perturbDirection(float& vx, float& vy, std::mt19937& rng) {
    constexpr float kMaxJitterRad = 22.0f * kDegToRad;
    std::uniform_real_distribution<float> jitterDist(-kMaxJitterRad, kMaxJitterRad);

    const float signX = (vx >= 0.0f) ? 1.0f : -1.0f;
    const float signY = (vy >= 0.0f) ? 1.0f : -1.0f;

    const float angle = std::atan2(vy, vx) + jitterDist(rng);
    float newVx = std::cos(angle) * kWorldSpeed;
    float newVy = std::sin(angle) * kWorldSpeed;

    constexpr float kMinComponent = kWorldSpeed * 0.25f;
    if (std::abs(newVx) < kMinComponent || (newVx * signX) < 0.0f) {
        newVx = signX * kMinComponent;
        newVy = signY * std::sqrt(std::max(0.0f, kWorldSpeed * kWorldSpeed - newVx * newVx));
    } else if (std::abs(newVy) < kMinComponent || (newVy * signY) < 0.0f) {
        newVy = signY * kMinComponent;
        newVx = signX * std::sqrt(std::max(0.0f, kWorldSpeed * kWorldSpeed - newVy * newVy));
    }

    vx = newVx;
    vy = newVy;
}

std::filesystem::path resolveAssetPath(const char* filename) {
#ifdef __EMSCRIPTEN__
    return std::filesystem::path("/assets") / filename;
#else
    std::filesystem::path fallback = std::filesystem::path("assets") / filename;
    if (const char* basePath = SDL_GetBasePath(); basePath != nullptr) {
        auto candidate = std::filesystem::path(basePath) / "assets" / filename;
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return fallback;
#endif
}

struct SoundEffect {
    SDL_AudioStream* stream = nullptr;
    Uint8* buffer = nullptr;
    Uint32 length = 0;

    bool load(const char* filename) {
        const auto path = resolveAssetPath(filename);
        SDL_AudioSpec spec{};
        if (!SDL_LoadWAV(path.string().c_str(), &spec, &buffer, &length)) {
            logError("Aviso: erro ao carregar audio", SDL_GetError());
            return false;
        }

        stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (!stream) {
            logError("Aviso: erro ao abrir stream de audio", SDL_GetError());
            SDL_free(buffer);
            buffer = nullptr;
            length = 0;
            return false;
        }

        SDL_ResumeAudioStreamDevice(stream);
        return true;
    }

    void play() const {
        if (stream && buffer && length > 0) {
            SDL_ClearAudioStream(stream);
            SDL_PutAudioStreamData(stream, buffer, static_cast<int>(length));
        }
    }

    void destroy() {
        if (stream) {
            SDL_DestroyAudioStream(stream);
            stream = nullptr;
        }
        if (buffer) {
            SDL_free(buffer);
            buffer = nullptr;
        }
        length = 0;
    }
};

SDL_Texture* loadKnightTexture(SDL_Renderer* renderer) {
    const auto spritePath = resolveAssetPath("knight_sprites.bmp");

    SDL_Surface* surface = SDL_LoadBMP(spritePath.string().c_str());
    if (!surface) {
        logError("Erro ao carregar sprite", SDL_GetError());
        return nullptr;
    }

    const Uint32 colorKey = SDL_MapSurfaceRGB(surface, 255, 0, 255);
    SDL_SetSurfaceColorKey(surface, true, colorKey);

    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    SDL_DestroySurface(surface);

    if (!texture) {
        logError("Erro ao criar textura SDL3", SDL_GetError());
        return nullptr;
    }

    SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    return texture;
}

void drawFilledQuad(SDL_Renderer* renderer, Vec2 p0, Vec2 p1, Vec2 p2, Vec2 p3, SDL_FColor color) {
    const SDL_Vertex verts[4] = {
        {{p0.x, p0.y}, color, {0.0f, 0.0f}},
        {{p1.x, p1.y}, color, {0.0f, 0.0f}},
        {{p2.x, p2.y}, color, {0.0f, 0.0f}},
        {{p3.x, p3.y}, color, {0.0f, 0.0f}},
    };
    const int indices[6] = {0, 1, 2, 0, 2, 3};
    SDL_RenderGeometry(renderer, nullptr, verts, 4, indices, 6);
}

void drawIsoArena(SDL_Renderer* renderer, const Camera& cam, int hoverTx, int hoverTy) {
    const float g = static_cast<float>(kGridSize);
    const float thickness = kTileThickness * std::cos(cam.pitchRad);

    struct Edge {
        Vec2 a;
        Vec2 b;
        SDL_FColor shade;
    };
    const Edge edges[4] = {
        {{0.0f, 0.0f}, {g, 0.0f}, {0.13f, 0.15f, 0.21f, 1.0f}},
        {{g, 0.0f}, {g, g}, {0.11f, 0.13f, 0.18f, 1.0f}},
        {{g, g}, {0.0f, g}, {0.15f, 0.17f, 0.23f, 1.0f}},
        {{0.0f, g}, {0.0f, 0.0f}, {0.12f, 0.14f, 0.20f, 1.0f}},
    };

    for (const auto& edge : edges) {
        const Vec2 midWorld{(edge.a.x + edge.b.x) * 0.5f, (edge.a.y + edge.b.y) * 0.5f};
        const Vec2 midScreen = cam.worldToScreen(midWorld.x, midWorld.y);
        if (midScreen.y > cam.centerY && thickness > 0.5f) {
            const Vec2 sa = cam.worldToScreen(edge.a.x, edge.a.y);
            const Vec2 sb = cam.worldToScreen(edge.b.x, edge.b.y);
            drawFilledQuad(
                renderer,
                sa,
                sb,
                Vec2{sb.x, sb.y + thickness},
                Vec2{sa.x, sa.y + thickness},
                edge.shade
            );
        }
    }

    for (int ty = 0; ty < kGridSize; ++ty) {
        for (int tx = 0; tx < kGridSize; ++tx) {
            const Vec2 p0 = cam.worldToScreen(static_cast<float>(tx), static_cast<float>(ty));
            const Vec2 p1 = cam.worldToScreen(static_cast<float>(tx + 1), static_cast<float>(ty));
            const Vec2 p2 = cam.worldToScreen(static_cast<float>(tx + 1), static_cast<float>(ty + 1));
            const Vec2 p3 = cam.worldToScreen(static_cast<float>(tx), static_cast<float>(ty + 1));

            const bool even = ((tx + ty) % 2) == 0;
            SDL_FColor tileColor = even
                ? SDL_FColor{0.24f, 0.27f, 0.34f, 1.0f}
                : SDL_FColor{0.20f, 0.23f, 0.30f, 1.0f};

            if (tx == hoverTx && ty == hoverTy) {
                tileColor = SDL_FColor{0.34f, 0.40f, 0.52f, 1.0f};
            }

            drawFilledQuad(renderer, p0, p1, p2, p3, tileColor);

            SDL_SetRenderDrawColor(renderer, 34, 38, 50, 255);
            const SDL_FPoint outline[5] = {
                {p0.x, p0.y}, {p1.x, p1.y}, {p2.x, p2.y}, {p3.x, p3.y}, {p0.x, p0.y}
            };
            SDL_RenderLines(renderer, outline, 5);
        }
    }

    const Vec2 c0 = cam.worldToScreen(0.0f, 0.0f);
    const Vec2 c1 = cam.worldToScreen(g, 0.0f);
    const Vec2 c2 = cam.worldToScreen(g, g);
    const Vec2 c3 = cam.worldToScreen(0.0f, g);
    SDL_SetRenderDrawColor(renderer, 110, 125, 155, 255);
    const SDL_FPoint border[5] = {
        {c0.x, c0.y}, {c1.x, c1.y}, {c2.x, c2.y}, {c3.x, c3.y}, {c0.x, c0.y}
    };
    SDL_RenderLines(renderer, border, 5);
}

void drawShadow(SDL_Renderer* renderer, float cx, float cy, float rx, float ry) {
    constexpr int kSegments = 16;
    SDL_Vertex verts[kSegments + 1]{};
    int indices[kSegments * 3]{};

    const SDL_FColor shadowColor{0.0f, 0.0f, 0.0f, 0.38f};
    verts[0] = {{cx, cy}, shadowColor, {0.0f, 0.0f}};
    for (int i = 0; i < kSegments; ++i) {
        const float angle = (2.0f * std::numbers::pi_v<float> * static_cast<float>(i)) / static_cast<float>(kSegments);
        verts[i + 1] = {
            {cx + std::cos(angle) * rx, cy + std::sin(angle) * ry},
            shadowColor,
            {0.0f, 0.0f}
        };
        indices[i * 3 + 0] = 0;
        indices[i * 3 + 1] = i + 1;
        indices[i * 3 + 2] = (i + 1 < kSegments) ? (i + 2) : 1;
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(renderer, nullptr, verts, kSegments + 1, indices, kSegments * 3);
}

struct AppState {
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* knightTex = nullptr;
    SoundEffect wallHitSound;
    SoundEffect mouseHitSound;
    std::unordered_map<SDL_JoystickID, SDL_Gamepad*> gamepads;

    std::mt19937 rng{std::random_device{}()};
    SDL_Color tint{255, 255, 255, 255};

    Camera cam{};
    float targetYawRad = 0.0f;
    int pitchStep = 0;
    int stickXState = 0;  // -1, 0, +1 for edge-triggered analog stick
    int stickYState = 0;

    float wx = 2.5f;
    float wy = 2.0f;
    float vx = kWorldSpeed * std::cos(0.6f);
    float vy = kWorldSpeed * std::sin(0.6f);

    float animTimer = 0.0f;
    int animFrame = 0;
    float mouseCooldown = 0.0f;
    Uint64 lastTicks = 0;
    bool running = true;
};

void rotateYawLeft(AppState& app) {
    app.targetYawRad -= 90.0f * kDegToRad;
}

void rotateYawRight(AppState& app) {
    app.targetYawRad += 90.0f * kDegToRad;
}

void pitchUp(AppState& app) {
    app.pitchStep = std::min(1, app.pitchStep + 1);
}

void pitchDown(AppState& app) {
    app.pitchStep = std::max(-1, app.pitchStep - 1);
}

void mainLoop(void* arg) {
    auto& app = *static_cast<AppState*>(arg);

    SDL_Event event{};
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_EVENT_QUIT:
                app.running = false;
                break;

            case SDL_EVENT_KEY_DOWN:
                if (!event.key.repeat) {
                    switch (event.key.key) {
                        case SDLK_ESCAPE:
                            app.running = false;
                            break;
                        case SDLK_LEFT:
                            rotateYawLeft(app);
                            break;
                        case SDLK_RIGHT:
                            rotateYawRight(app);
                            break;
                        case SDLK_UP:
                            pitchUp(app);
                            break;
                        case SDLK_DOWN:
                            pitchDown(app);
                            break;
                        default:
                            break;
                    }
                }
                break;

            case SDL_EVENT_GAMEPAD_ADDED: {
                const SDL_JoystickID id = event.gdevice.which;
                if (SDL_Gamepad* pad = SDL_OpenGamepad(id); pad != nullptr) {
                    app.gamepads[id] = pad;
                }
                break;
            }

            case SDL_EVENT_GAMEPAD_REMOVED: {
                const SDL_JoystickID id = event.gdevice.which;
                if (auto it = app.gamepads.find(id); it != app.gamepads.end()) {
                    SDL_CloseGamepad(it->second);
                    app.gamepads.erase(it);
                }
                break;
            }

            case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
                switch (event.gbutton.button) {
                    case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                    case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:
                        rotateYawLeft(app);
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                    case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER:
                        rotateYawRight(app);
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_UP:
                        pitchUp(app);
                        break;
                    case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                        pitchDown(app);
                        break;
                    default:
                        break;
                }
                break;

            case SDL_EVENT_GAMEPAD_AXIS_MOTION:
                if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) {
                    const Sint16 val = event.gaxis.value;
                    if (app.stickXState == 0) {
                        if (val < -kStickTrigger) {
                            app.stickXState = -1;
                            rotateYawLeft(app);
                        } else if (val > kStickTrigger) {
                            app.stickXState = 1;
                            rotateYawRight(app);
                        }
                    } else if (std::abs(val) < kStickRelease) {
                        app.stickXState = 0;
                    }
                } else if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) {
                    const Sint16 val = event.gaxis.value;
                    if (app.stickYState == 0) {
                        if (val < -kStickTrigger) {
                            app.stickYState = -1;
                            pitchUp(app);
                        } else if (val > kStickTrigger) {
                            app.stickYState = 1;
                            pitchDown(app);
                        }
                    } else if (std::abs(val) < kStickRelease) {
                        app.stickYState = 0;
                    }
                }
                break;

            default:
                break;
        }
    }

#ifdef __EMSCRIPTEN__
    if (!app.running) {
        emscripten_cancel_main_loop();
        return;
    }
#endif

    const Uint64 nowTicks = SDL_GetTicksNS();
    const float dt = std::min(static_cast<float>(nowTicks - app.lastTicks) / 1'000'000'000.0f, 0.05f);
    app.lastTicks = nowTicks;

    if (app.mouseCooldown > 0.0f) {
        app.mouseCooldown = std::max(0.0f, app.mouseCooldown - dt);
    }

    const float targetPitchRad = kPitchAnglesDeg[app.pitchStep + 1] * kDegToRad;
    const float lerpFactor = std::min(1.0f, dt * 12.0f);
    app.cam.yawRad += (app.targetYawRad - app.cam.yawRad) * lerpFactor;
    app.cam.pitchRad += (targetPitchRad - app.cam.pitchRad) * lerpFactor;

    int winW = 960;
    int winH = 640;
    SDL_GetWindowSize(app.window, &winW, &winH);
    app.cam.centerX = static_cast<float>(winW) * 0.5f;
    app.cam.centerY = static_cast<float>(winH) * 0.5f;

    app.wx += app.vx * dt;
    app.wy += app.vy * dt;

    bool collidedBorder = false;
    bool collidedMouse = false;

    const float minCoord = kKnightRadius;
    const float maxCoord = static_cast<float>(kGridSize) - kKnightRadius;

    if (app.wx <= minCoord) {
        app.wx = minCoord;
        app.vx = std::abs(app.vx);
        collidedBorder = true;
    } else if (app.wx >= maxCoord) {
        app.wx = maxCoord;
        app.vx = -std::abs(app.vx);
        collidedBorder = true;
    }

    if (app.wy <= minCoord) {
        app.wy = minCoord;
        app.vy = std::abs(app.vy);
        collidedBorder = true;
    } else if (app.wy >= maxCoord) {
        app.wy = maxCoord;
        app.vy = -std::abs(app.vy);
        collidedBorder = true;
    }

    int hoverTx = -1;
    int hoverTy = -1;
    const bool mouseInside = (SDL_GetWindowFlags(app.window) & SDL_WINDOW_MOUSE_FOCUS) != 0;
    if (mouseInside) {
        float mouseSX = 0.0f;
        float mouseSY = 0.0f;
        SDL_GetMouseState(&mouseSX, &mouseSY);

        const Vec2 mouseWorld = app.cam.screenToWorld(mouseSX, mouseSY);
        if (mouseWorld.x >= 0.0f && mouseWorld.x < static_cast<float>(kGridSize) &&
            mouseWorld.y >= 0.0f && mouseWorld.y < static_cast<float>(kGridSize)) {
            hoverTx = static_cast<int>(std::floor(mouseWorld.x));
            hoverTy = static_cast<int>(std::floor(mouseWorld.y));
        }

        if (app.mouseCooldown <= 0.0f) {
            const float dx = app.wx - mouseWorld.x;
            const float dy = app.wy - mouseWorld.y;
            const float distSq = dx * dx + dy * dy;
            const float minDist = kKnightRadius + kMouseRadius;

            if (distSq < minDist * minDist) {
                const float dist = std::sqrt(distSq);
                const float nx = (dist > 0.0001f) ? (dx / dist) : 1.0f;
                const float ny = (dist > 0.0001f) ? (dy / dist) : 0.0f;

                app.wx = std::clamp(mouseWorld.x + nx * minDist, minCoord, maxCoord);
                app.wy = std::clamp(mouseWorld.y + ny * minDist, minCoord, maxCoord);
                app.vx = nx * kWorldSpeed;
                app.vy = ny * kWorldSpeed;

                app.mouseCooldown = kMouseCooldownSeconds;
                collidedMouse = true;
            }
        }
    }

    if (collidedBorder || collidedMouse) {
        perturbDirection(app.vx, app.vy, app.rng);
        app.tint = randomBrightColor(app.rng);
        if (collidedMouse) {
            app.mouseHitSound.play();
        } else {
            app.wallHitSound.play();
        }
    }

    app.animTimer += dt;
    if (app.animTimer >= 1.0f / kAnimFps) {
        app.animTimer -= 1.0f / kAnimFps;
        app.animFrame = (app.animFrame + 1) % kFramesPerDir;
    }

    const Vec2 screenVel = app.cam.worldVelocityToScreen(app.vx, app.vy);
    const Direction dir = directionFromScreenVelocity(screenVel.x, screenVel.y);

    const Vec2 footPos = app.cam.worldToScreen(app.wx, app.wy);
    const SDL_FRect srcRect{
        static_cast<float>(app.animFrame * kFrameSize),
        static_cast<float>(static_cast<int>(dir) * kFrameSize),
        static_cast<float>(kFrameSize),
        static_cast<float>(kFrameSize)
    };
    const SDL_FRect dstRect{
        footPos.x - kSpriteDrawSize * 0.5f,
        footPos.y - kSpriteDrawSize * 0.88f,
        kSpriteDrawSize,
        kSpriteDrawSize
    };

    SDL_SetRenderDrawColor(app.renderer, 16, 19, 28, 255);
    SDL_RenderClear(app.renderer);

    drawIsoArena(app.renderer, app.cam, hoverTx, hoverTy);
    drawShadow(app.renderer, footPos.x, footPos.y, kSpriteDrawSize * 0.28f, kSpriteDrawSize * 0.24f * std::sin(app.cam.pitchRad));

    SDL_SetTextureColorMod(app.knightTex, app.tint.r, app.tint.g, app.tint.b);
    SDL_RenderTexture(app.renderer, app.knightTex, &srcRect, &dstRect);

    SDL_RenderPresent(app.renderer);
}

}  // namespace

int main() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        logError("Erro ao inicializar SDL3", SDL_GetError());
        return 1;
    }

    AppState app{};
    if (!SDL_CreateWindowAndRenderer("Knight Isométrico - SDL3", 960, 640, SDL_WINDOW_RESIZABLE, &app.window, &app.renderer)) {
        logError("Erro ao criar janela/renderer SDL3", SDL_GetError());
        SDL_Quit();
        return 1;
    }

    SDL_SetRenderVSync(app.renderer, 1);

    app.knightTex = loadKnightTexture(app.renderer);
    if (!app.knightTex) {
        SDL_DestroyRenderer(app.renderer);
        SDL_DestroyWindow(app.window);
        SDL_Quit();
        return 1;
    }

    app.wallHitSound.load("wall_hit.wav");
    app.mouseHitSound.load("mouse_hit.wav");
    app.lastTicks = SDL_GetTicksNS();

#ifdef __EMSCRIPTEN__
    emscripten_set_main_loop_arg(mainLoop, &app, 0, true);
#else
    while (app.running) {
        mainLoop(&app);
    }
#endif

    for (auto& [id, pad] : app.gamepads) {
        SDL_CloseGamepad(pad);
    }
    app.wallHitSound.destroy();
    app.mouseHitSound.destroy();
    SDL_DestroyTexture(app.knightTex);
    SDL_DestroyRenderer(app.renderer);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    return 0;
}
