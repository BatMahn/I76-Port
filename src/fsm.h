/*
 * fsm.h - the mission script interpreter (the "FSM" chunk, msn.h), rebuilt from I76.EXE.
 *
 * A mission has a set of stack machines sharing one code array and one table of variables (the chunk's
 * "constants": the scripts write them). I76.EXE keeps each machine in a 0x10bc-byte record (0x40b9d0 / 0x40ca80):
 * a 1,024-word stack, a 40-word argument stack at +0x1000, the result flag at +0x10a0, the code base, the
 * instruction pointer, the frame pointer, the stack pointer and the argument-stack pointer. A machine starts with
 * its arguments on the stack (each a reference to a variable), then a zero, then its start address, the frame
 * pointer on that last word.
 *
 * The instruction set (0x40ebb0; operand n):
 *    1 PUSH n         push the number n               8 JMP n     go to instruction n
 *    2 PUSHREF n      push a reference to frame[n]    9 JZ n      go to n if the result flag is 0
 *    3 PUSHVAL n      push frame[n]                  10 YIELD n   go to n and stop until the next tick
 *    4 ARGREF n       argument <- reference frame[n] 11 CALL n    push frame pointer and return address, go to n
 *    5 ARGVAL n       argument <- frame[n]           12 RET n     return, dropping n arguments; from the outermost
 *    6 ADJUST n       stack pointer += n                          frame the machine has finished
 *    7 DROP n         stack pointer -= n             13 ACTION n  run the action table's entry n (0x40d0d0), which
 *   14 NOT            result = !result                            clears the argument stack
 * One run executes at most 1,000 instructions (the original gives up there and returns to the game).
 *
 * Actions take references to variables. The table of 96 action names and their numbers is 0x40bf40's; the
 * arithmetic and comparison ones are implemented here exactly as 0x40d0d0 has them - including "dec", which
 * increments in the original (0x40d368 is the same inc as "inc" at 0x40d357). Everything that touches the world
 * goes to the callback.
 */
#ifndef I76_FSM_H
#define I76_FSM_H
#include <stdint.h>

#include "msn.h"

#define FSM_STACK     1024
#define FSM_ARGS      40
#define FSM_VAR_BASE  0x10000u    /* references >= this are variables; below, stack slots */
#define FSM_RUN_LIMIT 1000

enum {
    FSM_NULL, FSM_BEHAVE, FSM_ATTACK, FSM_SIT, FSM_GOTO, FSM_GUARD, FSM_DO, FSM_SET, FSM_INC, FSM_DEC, FSM_RAND,
    FSM_WHORAMMED, FSM_WHOSHOT, FSM_STARTTIMER, FSM_SUCCESS, FSM_SUCCESSALL, FSM_FAIL, FSM_FAILALL, FSM_FAILALLOBJ,
    FSM_CB, FSM_CBPRIOR, FSM_CBFROMPRIOR, FSM_PLAYSCENE, FSM_NEARESTENEMY, FSM_NEARESTBLG, FSM_TRUE, FSM_FALSE,
    FSM_ISEQUAL, FSM_ISGREATER, FSM_ISLESSER, FSM_TEST, FSM_ISWITHIN, FSM_ISSHOT, FSM_HPLESSER, FSM_AMMOLESSER,
    FSM_ISRAMMED, FSM_ISDEAD, FSM_ISLIT, FSM_TIMEGREATER, FSM_TIMELESSER, FSM_ISARRIVED, FSM_ISEQUALID,
    FSM_ISWITHINNAV, FSM_ISWITHINSQNAV, FSM_ISWITHINENEMY, FSM_ISATTACKED, FSM_WHOATTACKED, FSM_SETID, FSM_FOLLOW,
    FSM_TELEPORT, FSM_DESTROY, FSM_PLAYMOVIE, FSM_PUSHCAM, FSM_POPCAM, FSM_CAMOBJOBJ, FSM_CAMOBJDIR, FSM_CAMPOSOBJ,
    FSM_CAMPOSDIR, FSM_CAMTRANSOBJ, FSM_CAMF12, FSM_CAMTRANSDIR, FSM_CAMISARRIVED, FSM_ISKEYPRESS, FSM_TRIGGERGATE,
    FSM_EVADE, FSM_TOGGLEAVOID, FSM_ALLBLGDEAD, FSM_ALLENEMYDEAD, FSM_SETHELIHEIGHT, FSM_SETSKILL, FSM_ISATFOLLOW,
    FSM_CONTROL, FSM_CONTROLALL, FSM_DRIVECONTROL, FSM_CONTROLDONE, FSM_REVEAL, FSM_ISCBEMPTY, FSM_SETAGG,
    FSM_SETUSERRADAR, FSM_CBFROM, FSM_KILLCB, FSM_SALVAGE, FSM_SETSIREN, FSM_SETAVOID, FSM_SETMAXATTACKERS,
    FSM_CANSEE, FSM_ISAIRBORNE, FSM_TELEPORTOFFSET, FSM_ISGROOVESFAULT, FSM_HIDE, FSM_STARTCAR, FSM_SETLIGHTS,
    FSM_RACE, FSM_SETARTILLERY, FSM_SETARTILLERYRATE, FSM_STOPCB, FSM_ACTION_COUNT
};

typedef struct {
    uint32_t stack[FSM_STACK];
    uint32_t arg[FSM_ARGS];
    int      result, ip, fp, sp, ap;
    int      finished, error;
} fsm_vm;

typedef struct fsm_run fsm_run;
/* a world action: id = FSM_*, argc references in vm->arg (fsm_ref reads them). Returns the new result flag, or -1
 * to leave it unchanged */
typedef int (*fsm_action_fn)(void *user, fsm_run *run, int machine, int id, int argc);

fsm_run *fsm_start(const msn_fsm *prog, fsm_action_fn fn, void *user);
void fsm_free(fsm_run *r);
int  fsm_machines(const fsm_run *r);
fsm_vm *fsm_vm_of(fsm_run *r, int machine);
/* run one machine until it yields (0) or finishes (1); -1: it left its stack or code (vm->error is set) */
int  fsm_run_machine(fsm_run *r, int machine);
/* the word a reference points at (a variable or a stack slot), NULL if out of range */
int32_t *fsm_ref(fsm_run *r, int machine, uint32_t ref);
void fsm_seed(fsm_run *r, uint32_t seed);

const char *fsm_action_name(int id);
int fsm_action_id(const char *name);   /* -1: not one of the 96 */
const char *fsm_op_name(uint32_t op);
#endif
