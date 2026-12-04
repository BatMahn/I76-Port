#include "fsm.h"

#include <stdlib.h>
#include <string.h>

static const char *const action_names[FSM_ACTION_COUNT] = {
    "null", "behave", "attack", "sit", "goto", "guard", "do", "set", "inc", "dec", "rand", "whoRammed", "whoShot",
    "startTimer", "success", "successAll", "fail", "failAll", "failAllObj", "cb", "cbPrior", "cbFromPrior",
    "playScene", "nearestEnemy", "nearestBlg", "true", "false", "isEqual", "isGreater", "isLesser", "test",
    "isWithin", "isShot", "hpLesser", "ammoLesser", "isRammed", "isDead", "isLit", "timeGreater", "timeLesser",
    "isArrived", "isEqualId", "isWithinNav", "isWithinSqNav", "isWithinEnemy", "isAttacked", "whoAttacked", "setId",
    "follow", "teleport", "destroy", "playMovie", "pushCam", "popCam", "camObjObj", "camObjDir", "camPosObj",
    "camPosDir", "camTransObj", "camF12", "camTransDir", "camIsArrived", "isKeypress", "triggerGate", "evade",
    "toggleAvoid", "allBlgDead", "allEnemyDead", "setHeliHeight", "setSkill", "isAtFollow", "control", "controlAll",
    "driveControl", "controlDone", "reveal", "isCBEmpty", "setAgg", "setUserRadar", "cbFrom", "killCB", "salvage",
    "setSiren", "setAvoid", "setMaxAttackers", "canSee", "isAirborne", "teleportOffset", "isGroovesFault", "hide",
    "startCar", "setLights", "race", "setArtillery", "setArtilleryRate", "stopCB",
};

static const char *const op_names[15] = { "?", "PUSH", "PUSHREF", "PUSHVAL", "ARGREF", "ARGVAL", "ADJUST", "DROP", "JMP",
                                          "JZ", "YIELD", "CALL", "RET", "ACTION", "NOT" };

struct fsm_run {
    const msn_fsm *prog;
    int32_t  *var;
    int      *action;     /* the mission's action table as FSM_* ids (-1: unknown name) */
    fsm_vm   *vm;
    fsm_action_fn fn;
    void     *user;
    uint32_t  seed;
};

const char *fsm_action_name(int id) { return id >= 0 && id < FSM_ACTION_COUNT ? action_names[id] : "?"; }
const char *fsm_op_name(uint32_t op) { return op < 15 ? op_names[op] : "?"; }

int fsm_action_id(const char *name)
{
    for (int i = 0; i < FSM_ACTION_COUNT; i++)
        if (!strcmp(name, action_names[i])) return i;
    return -1;
}

fsm_run *fsm_start(const msn_fsm *p, fsm_action_fn fn, void *user)
{
    fsm_run *r = calloc(1, sizeof *r);
    if (!r) return NULL;
    r->prog = p;
    r->fn = fn;
    r->user = user;
    r->seed = 1;
    r->var = calloc((size_t)p->nconst + 1, sizeof *r->var);
    r->action = calloc((size_t)p->naction + 1, sizeof *r->action);
    r->vm = calloc((size_t)p->nmachine + 1, sizeof *r->vm);
    if (!r->var || !r->action || !r->vm) { fsm_free(r); return NULL; }
    for (int i = 0; i < p->nconst; i++) r->var[i] = (int32_t)p->constant[i];
    for (int i = 0; i < p->naction; i++) r->action[i] = fsm_action_id(p->action[i]);
    for (int i = 0; i < p->nmachine; i++) {
        /* 0x40ca80: arguments become references to variables; then a zero and the start address, frame on it */
        fsm_vm *vm = &r->vm[i];
        uint32_t n = p->machine[i].nargs;
        if (n > 40) n = 40;
        for (uint32_t k = 0; k < n; k++) vm->stack[k] = FSM_VAR_BASE + p->machine[i].arg[k];
        vm->stack[n] = 0;
        vm->stack[n + 1] = p->machine[i].start;
        vm->fp = (int)n + 1;
        vm->sp = (int)n + 2;
        vm->ip = (int)p->machine[i].start;
    }
    return r;
}

void fsm_free(fsm_run *r)
{
    if (!r) return;
    free(r->var);
    free(r->action);
    free(r->vm);
    free(r);
}

int fsm_machines(const fsm_run *r) { return r->prog->nmachine; }
fsm_vm *fsm_vm_of(fsm_run *r, int m) { return m >= 0 && m < r->prog->nmachine ? &r->vm[m] : NULL; }
void fsm_seed(fsm_run *r, uint32_t seed) { r->seed = seed; }

int32_t *fsm_ref(fsm_run *r, int m, uint32_t ref)
{
    if (ref >= FSM_VAR_BASE) return ref - FSM_VAR_BASE < (uint32_t)r->prog->nconst ? &r->var[ref - FSM_VAR_BASE] : NULL;
    return ref < FSM_STACK && m >= 0 && m < r->prog->nmachine ? (int32_t *)&r->vm[m].stack[ref] : NULL;
}

/* rand() as Microsoft's C runtime has it (15 bits of a 32-bit linear congruence); 0x496200 itself is still to be read */
static int crt_rand(fsm_run *r)
{
    r->seed = r->seed * 214013u + 2531011u;
    return (int)((r->seed >> 16) & 0x7fff);
}

static void action(fsm_run *r, int m, int entry)
{
    fsm_vm *vm = &r->vm[m];
    int id = entry >= 0 && entry < r->prog->naction ? r->action[entry] : -1;
    int32_t *a = vm->ap > 0 ? fsm_ref(r, m, vm->arg[0]) : NULL, *b = vm->ap > 1 ? fsm_ref(r, m, vm->arg[1]) : NULL;
    switch (id) {
    case FSM_SET: if (a && b) *a = *b; break;
    case FSM_INC: if (a) *a += 1; break;
    case FSM_DEC: if (a) *a += 1; break;   /* as the original: 0x40d368 increments */
    case FSM_RAND: if (a && b && *b) *a = crt_rand(r) % *b; break;
    case FSM_TRUE: vm->result = 1; break;
    case FSM_FALSE: vm->result = 0; break;
    case FSM_ISEQUAL: if (a && b) vm->result = *a == *b; break;
    case FSM_ISGREATER: if (a && b) vm->result = *a > *b; break;
    case FSM_ISLESSER: if (a && b) vm->result = *a < *b; break;
    default:
        if (r->fn) {
            int res = r->fn(r->user, r, m, id, vm->ap);
            if (res >= 0) vm->result = res;
        }
        break;
    }
    vm->ap = 0;
}

int fsm_run_machine(fsm_run *r, int m)
{
    fsm_vm *vm = fsm_vm_of(r, m);
    const msn_fsm *p = r->prog;
    if (!vm || vm->error) return -1;
    if (vm->finished) return 1;
    for (int count = 0; count < FSM_RUN_LIMIT; count++) {
        if (vm->ip < 0 || vm->ip >= p->ncode) { vm->error = 1; return -1; }
        uint32_t op = p->code[vm->ip].op;
        int32_t n = p->code[vm->ip].arg;
        int slot = vm->fp + n;
        switch (op) {
        case 1: case 2: case 3:
            if (vm->sp < 0 || vm->sp >= FSM_STACK || (op != 1 && (slot < 0 || slot >= FSM_STACK))) { vm->error = 2; return -1; }
            vm->stack[vm->sp++] = op == 1 ? (uint32_t)n : op == 2 ? (uint32_t)slot : vm->stack[slot];
            vm->ip++;
            break;
        case 4: case 5:
            if (vm->ap >= FSM_ARGS || slot < 0 || slot >= FSM_STACK) { vm->error = 3; return -1; }
            vm->arg[vm->ap++] = op == 4 ? (uint32_t)slot : vm->stack[slot];
            vm->ip++;
            break;
        case 6: vm->sp += n; vm->ip++; break;
        case 7: vm->sp -= n; vm->ip++; break;
        case 8: vm->ip = n; break;
        case 9: vm->ip = vm->result ? vm->ip + 1 : n; break;
        case 10: vm->ip = n; return 0;
        case 11:
            if (vm->sp < 0 || vm->sp + 2 > FSM_STACK) { vm->error = 2; return -1; }
            vm->stack[vm->sp] = (uint32_t)vm->fp;
            vm->fp = vm->sp + 1;
            vm->stack[vm->fp] = (uint32_t)(vm->ip + 1);
            vm->sp = vm->fp + 1;
            vm->ip = n;
            break;
        case 12: {
            if (vm->fp < 1 || vm->fp >= FSM_STACK) { vm->error = 2; return -1; }
            int fp = vm->fp;
            vm->ip = (int)vm->stack[fp];
            vm->sp = fp - n - 1;
            vm->fp = (int)vm->stack[fp - 1];
            if (vm->sp == 0) { vm->finished = 1; return 1; }
            break;
        }
        case 13: action(r, m, n); vm->ip++; break;
        case 14: vm->result = !vm->result; vm->ip++; break;
        default: vm->ip++; break;   /* "Unknown fsm assembler instuction": the original reports it and carries on */
        }
        if (vm->sp < 0 || vm->sp > FSM_STACK) { vm->error = 2; return -1; }
    }
    return 0;
}
