#include "pip_maze_native.h"
#include <math.h>
#include <string.h>

bool medve_pip_maze_begin(medve_pip_maze_t *game,int cells,
                          float side,uint32_t seed)
{
    if(!game || cells<2 || cells>MAZE_MAX ||
       !isfinite(side) || side<96.0f || side>240.0f)return false;
    medve_pip_maze_t next={0};
    maze_new(&next.maze,cells,side,seed); /* actual MIT upstream C */
    next.started=true;
    *game=next;
    return true;
}

bool medve_pip_maze_tick(medve_pip_maze_t *game,float ax,float ay,float dt)
{
    if(!game || !game->started || game->completed ||
       !isfinite(ax) || !isfinite(ay) || !isfinite(dt) ||
       dt<=0.0f || dt>0.08f || ax< -1.0f || ax>1.0f ||
       ay< -1.0f || ay>1.0f)return false;
    /* This preserves maze.c motion/collision/friction. Only the inputs
     * are mapped from a real touch button rather than a missing IMU. */
    maze_step(&game->maze,ax*1400.0f,ay*1400.0f,dt);
    ++game->ticks;
    if(maze_done(&game->maze)){
        game->completed=true;
        return true;
    }
    return false;
}

void medve_pip_maze_cancel(medve_pip_maze_t *game)
{
    if(game)game->started=false;
}
