#include <stdlib.h>
#include <math.h>
#include "raylib.h"
typedef float obs_t;
#include "pufferenv.h"

#define ACT_SIZES {2}
#define OBS_SIZE 5
#define NUM_ATNS 1

#define NUM_PIPES 3
#define BIRD_X 0.2f
#define BIRD_R 0.025f
#define GRAVITY 0.0025f
#define FLAP_VEL -0.032f
#define PIPE_SPEED 0.008f
#define PIPE_WIDTH 0.10f
#define GAP_HEIGHT 0.28f
#define PIPE_SPACING 0.50f
#define MAX_STEPS 1000

const int NOOP = 0;
const int FLAP = 1;

// Required struct. Floats only, n last.
struct Log {
    float perf;
    float score;
    float episode_return;
    float episode_length;
    float n;
};

typedef struct {
    float x;
    float gap_y;
    int passed;
} Pipe;

struct Env {
    Log log;
    Agent agents[1];
    int tag;
    int boundary_reached;
    int num_agents;
    unsigned int rng;
    int initialized;
    int tick;
    int pipes_passed;
    float episode_return;
    float bird_y;
    float bird_vy;
    Pipe pipes[NUM_PIPES];
};

typedef Env FlappyBird;

static float rand_float(unsigned int* rng, float min, float max) {
    return min + (rand_r(rng) / (float)RAND_MAX) * (max - min);
}

static void add_log(FlappyBird* env) {
    env->log.perf += fminf((float)env->tick / (float)MAX_STEPS, 1.0f);
    env->log.score += (float)env->pipes_passed;
    env->log.episode_return += env->episode_return;
    env->log.episode_length += (float)env->tick;
    env->log.n++;
}

static void compute_observations(FlappyBird* env) {
    // Find the closest pipe whose right edge hasn't passed the bird yet
    int next = 0;
    float best_dx = 999.0f;
    for (int i = 0; i < NUM_PIPES; i++) {
        float dx = (env->pipes[i].x + PIPE_WIDTH) - (BIRD_X - BIRD_R);
        if (dx >= 0.0f && dx < best_dx) {
            best_dx = dx;
            next = i;
        }
    }

    obs_t* obs = env->agents[0].observations;
    obs[0] = env->bird_y;
    obs[1] = env->bird_vy / 0.05f;
    obs[2] = env->pipes[next].x - BIRD_X;
    obs[3] = env->pipes[next].gap_y - env->bird_y;
    obs[4] = GAP_HEIGHT;
}

void puf_reset(FlappyBird* env) {
    if (!env->initialized) {
        env->tick = rand_r(&env->rng) % MAX_STEPS;
        env->initialized = 1;
    } else {
        env->tick = 0;
    }
    env->pipes_passed = 0;
    env->episode_return = 0.0f;
    env->bird_y = 0.5f;
    env->bird_vy = 0.0f;

    for (int i = 0; i < NUM_PIPES; i++) {
        env->pipes[i].x = 0.75f + i * PIPE_SPACING;
        env->pipes[i].gap_y = rand_float(&env->rng, 0.25f, 0.75f);
        env->pipes[i].passed = 0;
    }
    compute_observations(env);
}

void puf_step(FlappyBird* env) {
    env->tick++;
    int action = (int)env->agents[0].actions[0];
    env->agents[0].terminals[0] = 0;
    env->agents[0].rewards[0] = 0.01f;

    // 1. Bird vertical kinematics
    if (action == FLAP) {
        env->bird_vy = FLAP_VEL;
    }
    env->bird_vy += GRAVITY;
    env->bird_y += env->bird_vy;

    // 2. Floor & ceiling collision
    if (env->bird_y - BIRD_R < 0.0f || env->bird_y + BIRD_R > 1.0f) {
        env->agents[0].terminals[0] = 1;
        env->agents[0].rewards[0] = -1.0f;
        env->episode_return += env->agents[0].rewards[0];
        add_log(env);
        puf_reset(env);
        return;
    }

    // 3. Scroll all pipes first so spacing is exact
    for (int i = 0; i < NUM_PIPES; i++) {
        env->pipes[i].x -= PIPE_SPEED;
    }

    float rightmost_x = 0.0f;
    for (int i = 0; i < NUM_PIPES; i++) {
        if (env->pipes[i].x > rightmost_x) {
            rightmost_x = env->pipes[i].x;
        }
    }

    for (int i = 0; i < NUM_PIPES; i++) {
        Pipe* p = &env->pipes[i];

        if (p->x + PIPE_WIDTH < 0.0f) {
            p->x = rightmost_x + PIPE_SPACING;
            p->gap_y = rand_float(&env->rng, 0.25f, 0.75f);
            p->passed = 0;
            rightmost_x = p->x;
        }

        int in_x = (BIRD_X + BIRD_R > p->x) && (BIRD_X - BIRD_R < p->x + PIPE_WIDTH);
        if (in_x) {
            float gap_top = p->gap_y - GAP_HEIGHT * 0.5f;
            float gap_bot = p->gap_y + GAP_HEIGHT * 0.5f;
            if (env->bird_y - BIRD_R < gap_top || env->bird_y + BIRD_R > gap_bot) {
                env->agents[0].terminals[0] = 1;
                env->agents[0].rewards[0] = -1.0f;
                env->episode_return += env->agents[0].rewards[0];
                add_log(env);
                puf_reset(env);
                return;
            }
        }

        if (!p->passed && p->x + PIPE_WIDTH < BIRD_X - BIRD_R) {
            p->passed = 1;
            env->pipes_passed++;
            env->agents[0].rewards[0] += 1.0f;
        }
    }

    env->episode_return += env->agents[0].rewards[0];

    // 4. Max episode horizon truncation
    if (env->tick >= MAX_STEPS) {
        env->agents[0].terminals[0] = 1;
        add_log(env);
        puf_reset(env);
        return;
    }

    compute_observations(env);
}

void puf_render(FlappyBird* env) {
    const int W = 480, H = 640;
    if (!IsWindowReady()) {
        InitWindow(W, H, "PufferLib Flappy Bird");
        SetTargetFPS(60);
    }
    if (IsKeyDown(KEY_ESCAPE)) {
        exit(0);
    }

    // Hold Left Shift + Spacebar to test physics manually!
    if (IsKeyDown(KEY_LEFT_SHIFT)) {
        env->agents[0].actions[0] = IsKeyDown(KEY_SPACE) ? FLAP : NOOP;
    }

    BeginDrawing();
    ClearBackground((Color){12, 24, 36, 255});

    // Draw pipes (top and bottom halves)
    for (int i = 0; i < NUM_PIPES; i++) {
        Pipe* p = &env->pipes[i];
        int px = (int)(p->x * W);
        int pw = (int)(PIPE_WIDTH * W);
        int gap_top = (int)((p->gap_y - GAP_HEIGHT * 0.5f) * H);
        int gap_bot = (int)((p->gap_y + GAP_HEIGHT * 0.5f) * H);

        DrawRectangle(px, 0, pw, gap_top, (Color){46, 184, 92, 255});
        DrawRectangle(px, gap_bot, pw, H - gap_bot, (Color){46, 184, 92, 255});
    }

    // Draw bird
    int bx = (int)(BIRD_X * W);
    int by = (int)(env->bird_y * H);
    int br = (int)(BIRD_R * H);
    DrawCircle(bx, by, (float)br, (Color){255, 204, 0, 255});

    DrawText(TextFormat("Score: %d", env->pipes_passed), 16, 16, 24, WHITE);
    EndDrawing();
    puf_web_vsync();
}

void puf_close(FlappyBird* env) {
    if (IsWindowReady()) {
        CloseWindow();
    }
}

void puf_log(Log* log, Dict* out) {
    dict_set(out, "perf", log->perf);
    dict_set(out, "score", log->score);
    dict_set(out, "episode_return", log->episode_return);
    dict_set(out, "episode_length", log->episode_length);
    dict_set(out, "n", log->n);
}

void puf_init(FlappyBird* env, Dict* kwargs) {
    static unsigned int global_seed = 1;
    env->rng = (global_seed++ * 2654435761u) | 1u;
    env->num_agents = 1;
    env->agents[0].policy = 0;
    env->agents[0].action_mask = NULL;
}