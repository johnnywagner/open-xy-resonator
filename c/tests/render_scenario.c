/* render a scenario: lines "<sample> on <note> <vel>" | "<sample> off <note>" | "<sample> set <param> <value>"; header "sr <hz> len <samples>" */
#include "../resonator.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static const char *NAMES[RES_NUM_PARAMS] = { "type","bloom","tune","shimmer","ripple","spin","whoop","scan","attack","decay","sustain","release","modes","root" };
typedef struct { long t; char cmd[8]; char a[16]; float b; } ev;
int main(int argc, char **argv){
    FILE *f = fopen(argv[1], "r"); float sr; long len; if (fscanf(f, "sr %f len %ld\n", &sr, &len) != 2) return 1;
    ev E[4096]; int ne = 0; char line[256];
    while (fgets(line, sizeof line, f)){ ev x; memset(&x, 0, sizeof x); int c = sscanf(line, "%ld %7s %15s %f", &x.t, x.cmd, x.a, &x.b); if (c >= 3) E[ne++] = x; }
    fclose(f);
    static res_engine e; res_init(&e, sr);
    float *out = calloc(len, sizeof(float)); int bs = argc > 3 ? atoi(argv[3]) : 128;
    int ei = 0;
    for (long o = 0; o < len; o += bs){
        while (ei < ne && E[ei].t <= o){
            ev *x = &E[ei++];
            if (!strcmp(x->cmd, "on")) res_note_on(&e, atoi(x->a), x->b);
            else if (!strcmp(x->cmd, "off")) res_note_off(&e, atoi(x->a));
            else for (int p = 0; p < RES_NUM_PARAMS; p++) if (!strcmp(NAMES[p], x->a)) res_set(&e, (res_param)p, x->b);
        }
        int n = len - o < bs ? (int)(len - o) : bs;
        res_process(&e, out + o, n);
    }
    FILE *g = fopen(argv[2], "wb"); fwrite(out, sizeof(float), len, g); fclose(g); return 0;
}
