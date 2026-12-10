#include <stdlib.h>
#include <string.h>
#include "raylib.h"

typedef unsigned char obs_t;
#include "pufferenv.h"

#define ACT_SIZES {2}   // 0 = stay/drop to floor (y=0), 1 = flap to roof (y=1)
#define OBS_SIZE 2      // [wall_on_floor, wall_on_roof]
#define NUM_ATNS 1
#define FLAPPY_FRAMES 12

const unsigned char DOWN = 0;
const unsigned char UP = 1;

// Required struct. Only use floats!
struct Log {
    float perf;
    float score;
    float episode_return;
    float episode_length;
    float n; // Required as the last field
};

struct Env {
    Log log; // Required first field
    Agent agents[1];
    int tag;              // Required by src/pufferl.cu
    int boundary_reached; // Required by src/pufferl.cu
    int num_agents;
    int max_steps;
    int tick;
    int bird_y;   // 0 = floor, 1 = roof
    int wall_y;   // 0 = wall on floor, 1 = wall on roof
    unsigned int rng;
};

typedef Env FlappyTiny;

void add_log(FlappyTiny* env) {
    // Normalize perf between 0 and 1 based on survival length
    env->log.perf += (float)env->tick / (float)env->max_steps;
    env->log.score += (float)env->tick;
    env->log.episode_length += (float)env->tick;
    env->log.episode_return += (float)env->tick + env->agents[0].rewards[0];
    env->log.n++;
}

static void spawn_wall(FlappyTiny* env) {
    obs_t* obs = env->agents[0].observations;
    env->wall_y = rand_r(&env->rng) % 2; // 0 (floor wall) or 1 (roof wall)
    obs[0] = (env->wall_y == 0) ? 1 : 0; // wall_on_floor
    obs[1] = (env->wall_y == 1) ? 1 : 0; // wall_on_roof
}

void puf_reset(FlappyTiny* env) {
    env->tick = 0;
    env->bird_y = 0;
    spawn_wall(env);
}

void puf_step(FlappyTiny* env) {
    env->tick += 1;
    int action = (int)env->agents[0].actions[0];
    env->agents[0].terminals[0] = 0;
    env->agents[0].rewards[0] = 0;

    // Move bird: 0 = floor, 1 = roof
    env->bird_y = (action == UP) ? 1 : 0;

    // Check wall collision (-1 reward per Joseph's guide)
    if (env->bird_y == env->wall_y) {
        env->agents[0].terminals[0] = 1;
        env->agents[0].rewards[0] = -1.0f;
        add_log(env);
        puf_reset(env);
        return;
    }

    // Survived max_steps without hitting a wall
    if (env->tick >= env->max_steps) {
        env->agents[0].terminals[0] = 1;
        env->agents[0].rewards[0] = 0.0f;
        add_log(env);
        puf_reset(env);
        return;
    }

    // Advance to next wall column
    spawn_wall(env);
}

void puf_render(FlappyTiny* env) {
    if (!IsWindowReady()) {
        InitWindow(256, 256, "PufferLib Flappy Tiny");
        SetTargetFPS(10);
    }
    int px = 128;
    for (int f = 0; f < FLAPPY_FRAMES; f++) {
        if (IsKeyDown(KEY_ESCAPE)) {
            exit(0);
        }
        BeginDrawing();
        ClearBackground((Color){6, 24, 24, 255});

        // Draw incoming wall (red) on right column (x = 128)
        int wall_screen_y = (env->wall_y == 1) ? 0 : px;
        DrawRectangle(px, wall_screen_y, px, px, (Color){187, 0, 0, 255});

        // Draw bird (cyan) on left column (x = 0)
        int bird_screen_y = (env->bird_y == 1) ? 0 : px;
        DrawRectangle(0, bird_screen_y, px, px, (Color){0, 187, 187, 255});

        EndDrawing();
        puf_web_vsync();
    }
}

void puf_close(FlappyTiny* env) {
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

void puf_init(Env* env, Dict* kwargs) {
    env->num_agents = 1;
    env->max_steps = dict_get(kwargs, "max_steps");
    env->agents[0].action_mask = NULL;
    env->agents[0].policy = 0;
}
