/* Source-based N2 game regression: real upstream maze.c and its physics.
 * No generated rewards: only the first actual finish can grant care.
 */
#include "pip_maze_native.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static void bfs_connected(const maze_t *m)
{
    int visited[MAZE_MAX][MAZE_MAX]={{0}};
    int qx[MAZE_MAX*MAZE_MAX],qy[MAZE_MAX*MAZE_MAX],count=0,tail=0;
    qx[tail]=qy[tail]=0;tail++;visited[0][0]=1;
    const int dx[4]={1,0,-1,0},dy[4]={0,1,0,-1};
    while(count<tail){
        int x=qx[count],y=qy[count];count++;
        for(int d=0;d<4;d++){
            int nx=x+dx[d],ny=y+dy[d];
            if(nx<0||ny<0||nx>=m->n||ny>=m->n||visited[nx][ny])continue;
            if(maze_wall(m,x,y,d))continue;
            visited[nx][ny]=1;
            qx[tail]=nx;qy[tail]=ny;tail++;
        }
    }
    assert(tail==m->n*m->n);
}

/* BFS supplies cell centres only: the source physics moves the ball,
 * with the same five inputs as touch (four arrows and no input). */
static void drive_to_exit(uint32_t seed)
{
    medve_pip_maze_t game = {0};
    assert(medve_pip_maze_begin(&game, 5, 168.0f, seed));
    const int n = game.maze.n, end = n*n-1;
    const int dx[] = {1,0,-1,0}, dy[] = {0,1,0,-1};
    int queue[MAZE_MAX*MAZE_MAX], previous[MAZE_MAX*MAZE_MAX];
    int path[MAZE_MAX*MAZE_MAX], head=0, tail=0, length=0;
    for (int i=0; i<n*n; ++i) previous[i]=-1;
    queue[tail++]=0; previous[0]=0;
    while (head<tail) {
        const int node=queue[head++], x=node%n, y=node/n;
        for (int dir=0; dir<4; ++dir) {
            const int nx=x+dx[dir], ny=y+dy[dir], next=ny*n+nx;
            if (nx<0 || nx>=n || ny<0 || ny>=n || previous[next]!=-1 ||
                maze_wall(&game.maze,x,y,dir)) continue;
            previous[next]=node; queue[tail++]=next;
        }
    }
    assert(previous[end]>=0);
    for (int p=end; p; p=previous[p]) path[length++]=p;
    while (length && !game.completed) {
        const int node=path[--length];
        const float tx=(node%n+0.5f)*game.maze.c, ty=(node/n+0.5f)*game.maze.c;
        int frame;
        for (frame=0; frame<1200; ++frame) {
            const float ex=tx-game.maze.x, ey=ty-game.maze.y;
            if (hypotf(ex,ey)<6.0f && hypotf(game.maze.vx,game.maze.vy)<19.0f) break;
            const float sx=8*ex-4*game.maze.vx, sy=8*ey-4*game.maze.vy;
            float ax=0, ay=0;
            if (fabsf(sx)>fabsf(sy)) {
                if (fabsf(sx)>20) ax=copysignf(1,sx);
            } else if (fabsf(sy)>20) {
                ay=copysignf(1,sy);
            }
            if (medve_pip_maze_tick(&game,ax,ay,0.016f)) break;
        }
        assert(frame<1200);
    }
    assert(game.completed);
    const uint32_t ticks=game.ticks;
    assert(!medve_pip_maze_tick(&game,0,0,0.016f) && game.ticks==ticks);
}

int main(void)
{
    medve_pip_maze_t a={0},b={0};
    assert(!medve_pip_maze_begin(NULL,5,168,123));
    assert(!medve_pip_maze_begin(&a,1,168,123));
    assert(!medve_pip_maze_begin(&a,13,168,123));
    assert(!medve_pip_maze_begin(&a,5,0,123));
    assert(!medve_pip_maze_begin(&a,5,NAN,123));
    assert(medve_pip_maze_begin(&a,5,168,123));
    assert(medve_pip_maze_begin(&b,5,168,123));
    assert(memcmp(&a.maze,&b.maze,sizeof a.maze)==0);
    assert(a.started && !a.completed && a.ticks==0);
    const medve_pip_maze_t before=a;
    assert(!medve_pip_maze_begin(&a,6,INFINITY,9));
    assert(memcmp(&a,&before,sizeof a)==0);
    assert(!medve_pip_maze_tick(&a,0,0,0));
    assert(!medve_pip_maze_tick(&a,0,0,1));
    assert(!medve_pip_maze_tick(&a,NAN,0,0.02f));
    assert(!medve_pip_maze_tick(&a,2,0,0.02f));
    assert(a.ticks==0);
    for(uint32_t seed=1;seed<=60;seed++){
        assert(medve_pip_maze_begin(&b,5,168,seed));
        bfs_connected(&b.maze);
        drive_to_exit(seed);
        assert(!medve_pip_maze_tick(&b,0.0f,0.0f,0.04f));
        assert(b.ticks==1);
        assert(isfinite(b.maze.x)&&isfinite(b.maze.y));
    }
    assert(medve_pip_maze_begin(&a,5,168,123));
    for(unsigned i=0;i<2000;i++){
        /* Stress original collision with rapidly reversed touch input. */
        const float ax=(i&1)?1.0f:-1.0f;
        (void)medve_pip_maze_tick(&a,ax,0,0.016f);
        assert(isfinite(a.maze.x) && isfinite(a.maze.y));
        assert(a.maze.x>=0 && a.maze.x<=168);
        assert(a.maze.y>=0 && a.maze.y<=168);
    }
    assert(medve_pip_maze_begin(&a,5,168,123));
    a.maze.x=(a.maze.n-0.5f)*a.maze.c;
    a.maze.y=(a.maze.n-0.5f)*a.maze.c;
    assert(medve_pip_maze_tick(&a,0,0,0.016f));
    assert(a.completed);
    const uint32_t ticks=a.ticks;
    assert(!medve_pip_maze_tick(&a,0,0,0.016f));
    assert(a.ticks==ticks);
    medve_pip_maze_cancel(&a);
    assert(!a.started);
    assert(!medve_pip_maze_tick(&a,0,0,0.016f));
    puts("Pip N2: original C maze generation/physics, touchscreen input bounds and one-shot win OK");
    return 0;
}
