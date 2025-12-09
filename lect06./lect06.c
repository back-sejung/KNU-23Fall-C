#include <stdio.h>

#include <stdlib.h>

#include <unistd.h>

#include <signal.h>

#include <sys/wait.h>

#include <time.h>


#define NCHILD 10

#define TIME_QUANTUM 3

#define TICK 1


typedef enum {READY, RUNNING, SLEEP, DONE} state_t;


// ------------------- PCB -------------------

typedef struct {

    pid_t pid;

    int tq;             // 남은 타임퀀텀

    int wait_time;      // 대기 시간

    int sleep_remain;   // sleep 남은 시간

    state_t state;      // 프로세스 상태

} pcb_t;


pcb_t pcb[NCHILD];

int current = -1;


// ------------------- 함수 선언 -------------------

void timer_handler(int sig);

void child_io_handler(int sig, siginfo_t *info, void *ucontext);

void child_exit_handler(int sig, siginfo_t *info, void *ucontext);

void schedule_next();


// ------------------- 자식 코드 -------------------

void child_sig_handler(int sig) {

    static int cpu_burst = -1;


    if (cpu_burst < 0)

        cpu_burst = (rand() % 10) + 1;


    cpu_burst--;


    if (cpu_burst <= 0) {

        int do_io = rand() % 2; // 50% 확률로 I/O


        if (do_io) {

            kill(getppid(), SIGUSR2); // 부모에게 I/O 요청

            cpu_burst = (rand() % 10) + 1; // 새 CPU burst

        } else {

            exit(0); // 종료

        }

    }

}


void child_work() {

    srand(getpid());


    struct sigaction sa;

    sa.sa_handler = child_sig_handler;

    sigemptyset(&sa.sa_mask);

    sa.sa_flags = 0;

    sigaction(SIGUSR1, &sa, NULL);


    while (1) pause(); // 부모가 SIGUSR1 보내면 실행

}


// ------------------- 스케줄러 -------------------

void schedule_next() {

    int start = current;

    do {

        current = (current + 1) % NCHILD;

        if (pcb[current].state == READY) {

            pcb[current].state = RUNNING;

            pcb[current].tq = TIME_QUANTUM;

            kill(pcb[current].pid, SIGUSR1);

            return;

        }

    } while (current != start);

    current = -1; // READY 없음

}


void timer_handler(int sig) {

    alarm(TICK);


    // READY 큐 대기 시간 증가

    for (int i = 0; i < NCHILD; i++) {

        if (pcb[i].state == READY)

            pcb[i].wait_time++;

    }


    // SLEEP 큐 처리

    for (int i = 0; i < NCHILD; i++) {

        if (pcb[i].state == SLEEP) {

            pcb[i].sleep_remain--;

            if (pcb[i].sleep_remain <= 0) {

                pcb[i].state = READY;

                pcb[i].tq = TIME_QUANTUM;

            }

        }

    }


    // RUNNING 프로세스 체크

    if (current < 0 || pcb[current].state != RUNNING) {

        schedule_next();

        return;

    }


    // RUNNING 시그널

    kill(pcb[current].pid, SIGUSR1);


    pcb[current].tq--;


    // 타임퀀텀 소진 시

    if (pcb[current].tq <= 0) {

        pcb[current].state = READY;

        schedule_next();

    }

}


// ------------------- I/O 처리 -------------------

void child_io_handler(int sig, siginfo_t *info, void *ucontext) {

    pid_t sender = info->si_pid;

    for (int i = 0; i < NCHILD; i++) {

        if (pcb[i].pid == sender && pcb[i].state == RUNNING) {

            pcb[i].state = SLEEP;

            pcb[i].sleep_remain = (rand() % 5) + 1;

            schedule_next();

            break;

        }

    }

}


// ------------------- 자식 종료 처리 -------------------

void child_exit_handler(int sig, siginfo_t *info, void *ucontext) {

    pid_t pid = info->si_pid;

    int status;

    waitpid(pid, &status, WNOHANG); // zombie 제거


    for (int i = 0; i < NCHILD; i++) {

        if (pcb[i].pid == pid) {

            pcb[i].state = DONE;

            if (current == i) schedule_next();

            break;

        }

    }

}


// ------------------- 메인 -------------------

int main() {

    srand(time(NULL));


    // ------------------- 타이머 SIGALRM -------------------

    struct sigaction sa;

    sa.sa_handler = timer_handler;

    sigemptyset(&sa.sa_mask);

    sa.sa_flags = 0;

    sigaction(SIGALRM, &sa, NULL);


    // ------------------- I/O SIGUSR2 -------------------

    struct sigaction sio;

    sio.sa_sigaction = child_io_handler;

    sigemptyset(&sio.sa_mask);

    sio.sa_flags = SA_SIGINFO;

    sigaction(SIGUSR2, &sio, NULL);


    // ------------------- 종료 SIGCHLD -------------------

    struct sigaction sext;

    sext.sa_sigaction = child_exit_handler;

    sigemptyset(&sext.sa_mask);

    sext.sa_flags = SA_SIGINFO;

    sigaction(SIGCHLD, &sext, NULL);


    // ------------------- 자식 생성 -------------------

    for (int i = 0; i < NCHILD; i++) {

        pid_t pid = fork();

        if (pid < 0) { perror("fork"); exit(1); }

        if (pid == 0) child_work();


        pcb[i].pid = pid;

        pcb[i].state = READY;

        pcb[i].tq = TIME_QUANTUM;

        pcb[i].wait_time = 0;

        pcb[i].sleep_remain = 0;

    }


    printf("RR Scheduling Start...\n");


    alarm(TICK);


    // ------------------- 모든 자식 종료까지 대기 -------------------

    while (1) {

        int done = 1;

        for (int i = 0; i < NCHILD; i++) {

            if (pcb[i].state != DONE) done = 0;

        }

        if (done) break;

        pause();

    }


    // ------------------- 평균 대기시간 계산 -------------------

    double sum = 0;

    for (int i = 0; i < NCHILD; i++)

        sum += pcb[i].wait_time;


    printf("\nAverage Waiting Time = %.2f\n", sum / NCHILD);


    return 0;

}
