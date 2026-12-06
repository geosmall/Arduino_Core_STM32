/*
 * This file is part of Cleanflight.
 *
 * Cleanflight is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * Cleanflight is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with Cleanflight.  If not, see <http://www.gnu.org/licenses/>.
 */

/*
 * Attribution:
 *   Original source: INav Flight Controller (https://github.com/iNavFlight/inav)
 *   File: src/main/scheduler/scheduler.h
 *   Version: 9.0.0 (January 2025)
 *
 * ARDUINO: Changes from INav original (13 locations):
 *   1. Line ~43: Replace common/time.h with inline type definitions (timeDelta_t, timeUs_t, timeMs_t)
 *   2. Line ~59: Add SCHEDULER_DELAY_LIMIT constant (from INav config)
 *   3. Line ~62: Add SCHEDULER_MAX_TASKS for library array sizing (TASK_COUNT unavailable at compile)
 *   4. Line ~68: Utility macros MAX, MIN (UNUSED now in core, commented out here)
 *   5. Line ~143: Add #ifndef SCHEDULER_TASK_LIST_DEFINED guard for user task enum
 *   6. Line ~151: Define TASK_NONE/TASK_SELF as macros (fixed values 254/255 for library compatibility)
 *   7. Line ~181: Replace extern cfTasks[TASK_COUNT] with pointer passed to schedulerInit()
 *   8. Line ~188: Add extern "C" guards for C++ compatibility
 *   9. Line ~200: schedulerInit() accepts tasks array pointer and taskCount (INav uses void parameter)
 *  10. Line ~229: Add SCHEDULER_TASK_SYSTEM_INIT convenience macro
 *  11. Line ~84: Betaflight fit check constants (scheduler.h, Betaflight f97bdbcf5)
 *  12. Line ~177: cfTask_t gains fitCheckNeverDefer and anticipatedExecutionTime (appended)
 *  13. Line ~205: Fit check API (SCHEDULER_FIT_CHECK builds): schedulerSetFitCheck(), schedulerSetNextStateTime(),
 *      schedulerGetNextStateTime()
 */

#pragma once

// ARDUINO: Replace INav common/time.h with inline definitions
// #include "common/time.h"
#include <stdbool.h>
#include <stdint.h>

//=============================================================================
// ARDUINO: Time types (from INav common/time.h)
//=============================================================================
typedef int32_t timeDelta_t;      // time difference, signed (overflows ~35 min)
typedef uint64_t timeUs_t;        // microsecond time, 64-bit
typedef uint32_t timeMs_t;        // millisecond time
#define TIMEUS_MAX UINT64_MAX

//=============================================================================
// ARDUINO: Configuration constants
//=============================================================================
#define SCHEDULER_DELAY_LIMIT 10   // 10us minimum period (100 kHz max)

// Maximum tasks supported (for queue array sizing in library)
// Library is compiled before sketch, so TASK_COUNT is not available
#ifndef SCHEDULER_MAX_TASKS
#define SCHEDULER_MAX_TASKS 16
#endif

//=============================================================================
// ARDUINO: Utility macros (from INav common headers)
// Note: UNUSED now provided by core (wiring_constants.h)
//=============================================================================
// #ifndef UNUSED
// #define UNUSED(x) ((void)(x))
// #endif

#ifndef MAX
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#endif

#ifndef MIN
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#endif

//=============================================================================
// ARDUINO: Betaflight fit check constants (Betaflight src/main/scheduler/scheduler.h)
// Used only in a build with SCHEDULER_FIT_CHECK defined (see schedulerSetFitCheck()).
//=============================================================================
#define SCHED_TASK_DEFER_MASK           0x07 // Scheduler loop count is masked with this and when 0 long running tasks are processed

#define TASK_GUARD_MARGIN_MIN_US        3   // Add an amount to the estimate of a task duration
#define TASK_GUARD_MARGIN_MAX_US        6
#define TASK_GUARD_MARGIN_DOWN_STEP     50  // Fraction of a us to reduce task guard margin
#define TASK_GUARD_MARGIN_UP_STEP       1   // Fraction of a us to increase task guard margin

#define CHECK_GUARD_MARGIN_US           2   // Add a margin to the amount of time allowed for a check function to run

// Some tasks have occasional peaks in execution time so normal moving average duration estimation doesn't work
// Decay the estimated max task duration by 1/(1 << TASK_EXEC_TIME_SHIFT) on every invocation
#define TASK_EXEC_TIME_SHIFT            7

// Cap a single measured execution time when updating a task's anticipated
// duration, 0 = no cap.
#ifndef TASK_EXEC_TIME_CLAMP_US
#define TASK_EXEC_TIME_CLAMP_US         0
#endif

#define TASK_AGE_EXPEDITE_COUNT         1    // Make aged tasks more schedulable
#define TASK_AGE_EXPEDITE_SCALE         0.9f // By scaling their expected execution time

//=============================================================================
// INav Scheduler Types and API
//=============================================================================

typedef enum {
    TASK_PRIORITY_IDLE = 0,     // Disables dynamic scheduling, task is executed only if no other task is active this cycle
    TASK_PRIORITY_LOW = 1,
    TASK_PRIORITY_MEDIUM = 3,
    TASK_PRIORITY_MEDIUM_HIGH = 4,
    TASK_PRIORITY_HIGH = 5,
    TASK_PRIORITY_REALTIME = 18,
    TASK_PRIORITY_MAX = 255
} cfTaskPriority_e;

typedef struct {
    timeUs_t     maxExecutionTime;
    timeUs_t     totalExecutionTime;
    timeUs_t     averageExecutionTime;
} cfCheckFuncInfo_t;

typedef struct {
    const char * taskName;
    bool         isEnabled;
    uint8_t      staticPriority;
    timeDelta_t     desiredPeriod;
    timeUs_t     maxExecutionTime;
    timeUs_t     totalExecutionTime;
    timeUs_t     averageExecutionTime;
    timeDelta_t     latestDeltaTime;
} cfTaskInfo_t;

// ARDUINO: User defines cfTaskId_e in their own task_list.h header
// User enum only needs: TASK_SYSTEM=0, user tasks, TASK_COUNT
// TASK_NONE and TASK_SELF are defined as macros below (not in user enum)
#ifndef SCHEDULER_TASK_LIST_DEFINED
typedef enum {
    TASK_SYSTEM = 0,
    TASK_COUNT
} cfTaskId_e;
#endif

// ARDUINO: Service task IDs as macros (fixed values for library/sketch compatibility)
#define TASK_NONE  254
#define TASK_SELF  255

typedef struct {
    /* Configuration */
    const char * taskName;
    bool (*checkFunc)(timeUs_t currentTimeUs, timeDelta_t currentDeltaTimeUs);
    void (*taskFunc)(timeUs_t currentTimeUs);
    timeDelta_t desiredPeriod;         // target period of execution
    const uint8_t staticPriority;   // dynamicPriority grows in steps of this size, shouldn't be zero

    /* Scheduling */
    uint16_t dynamicPriority;       // measurement of how old task was last executed, used to avoid task starvation
    uint16_t taskAgeCycles;
    timeUs_t lastExecutedAt;        // last time of invocation
    timeUs_t lastSignaledAt;        // time of invocation event for event-driven tasks
    timeDelta_t taskLatestDeltaTime;

    /* Statistics */
    timeUs_t movingSumExecutionTime;  // moving sum over 32 samples
    timeUs_t maxExecutionTime;
    timeUs_t totalExecutionTime;    // total time consumed by task since boot

    /* ARDUINO: Betaflight fit check, used only with SCHEDULER_FIT_CHECK. Present in
     * every build, so the layout cannot differ between library and sketch; appended
     * so existing task tables keep their layout. */
    bool fitCheckNeverDefer;            // config: always a candidate, as Betaflight's TASK_SERIAL
    uint32_t anticipatedExecutionTime;  // fixed point expectation of next execution time (us << TASK_EXEC_TIME_SHIFT)
} cfTask_t;

// ARDUINO: Task array passed to schedulerInit() and stored internally
// INav uses: extern cfTask_t cfTasks[TASK_COUNT] resolved at link time
// Arduino:   User defines cfTasks[] in sketch, passes to schedulerInit(cfTasks, TASK_COUNT)
extern uint16_t averageSystemLoadPercent;

// ARDUINO: C++ compatibility
#ifdef __cplusplus
extern "C" {
#endif

void getCheckFuncInfo(cfCheckFuncInfo_t *checkFuncInfo);
void getTaskInfo(cfTaskId_e taskId, cfTaskInfo_t *taskInfo);
void rescheduleTask(cfTaskId_e taskId, timeDelta_t newPeriodUs);
void setTaskEnabled(cfTaskId_e taskId, bool newEnabledState);
timeDelta_t getTaskDeltaTime(cfTaskId_e taskId);
void schedulerResetTaskStatistics(cfTaskId_e taskId);

// ARDUINO: INav uses schedulerInit(void) with global cfTasks[]; we accept array and count
// Returns false if taskCount > SCHEDULER_MAX_TASKS (queue cannot hold all tasks)
bool schedulerInit(cfTask_t* tasks, uint8_t taskCount);
void scheduler(void);
void taskSystem(timeUs_t currentTimeUs);
void taskRunRealtimeCallbacks(timeUs_t currentTimeUs);

// ARDUINO: Betaflight's fit check (Betaflight src/main/scheduler/scheduler.c): a
// non-REALTIME task is started only if its anticipated execution time plus a guard
// fits before the next REALTIME deadline. Compiled in, and on from start-up, only
// when SCHEDULER_FIT_CHECK is defined for the whole build (the sketch's build_opt.h:
// -DSCHEDULER_FIT_CHECK), library included. Defined for the sketch alone, calls to
// these functions fail to link.
#ifdef SCHEDULER_FIT_CHECK
void schedulerSetFitCheck(bool enabled);   // run-time off/on, for comparisons
bool schedulerFitCheckEnabled(void);
void schedulerSetNextStateTime(timeDelta_t nextStateTime);
timeDelta_t schedulerGetNextStateTime(void);
#endif

#ifdef __cplusplus
}
#endif

#define TASK_PERIOD_HZ(hz) (1000000 / (hz))
#define TASK_PERIOD_MS(ms) ((ms) * 1000)
#define TASK_PERIOD_US(us) (us)

#define isSystemOverloaded() (averageSystemLoadPercent >= 100)

// ARDUINO: Convenience macro for TASK_SYSTEM initialization
#define SCHEDULER_TASK_SYSTEM_INIT { \
    .taskName = "SYSTEM", \
    .taskFunc = taskSystem, \
    .desiredPeriod = TASK_PERIOD_HZ(10), \
    .staticPriority = TASK_PRIORITY_MEDIUM_HIGH \
}
