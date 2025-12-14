/*

 * OS Scheduling Simulation: Stability Enhanced Version (using sigwait)

 * Compile: gcc -o scheduler_stable scheduler_stable.c -std=c11 -Wall

 * Run Example: ./scheduler_stable 3

 */



#define _GNU_SOURCE

#include <stdio.h>

#include <stdlib.h>

#include <unistd.h>

#include <signal.h>

#include <sys/types.h>

#include <sys/wait.h>

#include <time.h>

#include <errno.h>

#include <string.h>



#define NUM_CHILDREN 10

#define DEFAULT_TIME_QUANTUM 3 

#define MAX_PRIORITY 10

#define MIN_PRIORITY 1



#define STATE_READY 0

#define STATE_RUNNING 1

#define STATE_SLEEP 2

#define STATE_DONE 3



#define MSG_READY 99

#define MSG_TICK_DONE 100

#define MSG_IO_REQ 101

#define MSG_TERMINATE 102



typedef struct {

    pid_t pid;

    int pipe_fd_read;

    int pipe_fd_write;

    

    int state;

    int remaining_quantum;

    int io_wait_time;

    

    int initial_priority;

    int priority;

    int continuous_cpu_ticks;

    

    int creation_time;

    int termination_time;

    int total_waiting_time;

    int total_cpu_burst;

    

} PCB;



PCB pcbs[NUM_CHILDREN];

int processes_alive = NUM_CHILDREN;

int current_global_time = 0;

int context_switch_count = 0;



void child_process_logic(int read_fd, int write_fd, int initial_burst, int initial_p);

void parent_process_logic(int time_quantum_setting);

void print_performance_analysis(int tq, int total_ticks);





int main(int argc, char *argv[]) {

    srand(time(NULL));



    int tq = DEFAULT_TIME_QUANTUM;

    if (argc > 1) { tq = atoi(argv[1]); if (tq <= 0) tq = 1; }



    // 시작 문구 최소화

    printf("=== DYNAMIC PRIORITY RR SIMULATION (TQ: %d) ===\n", tq);



    for (int i = 0; i < NUM_CHILDREN; i++) {

        int fd_p2c[2], fd_c2p[2];

        int initial_burst = (rand() % 10) + 1; 

        int initial_p = (rand() % (MAX_PRIORITY - MIN_PRIORITY + 1)) + MIN_PRIORITY;



        if (pipe(fd_p2c) == -1 || pipe(fd_c2p) == -1) { perror("Pipe failed"); exit(1); }



        pid_t pid = fork();

        if (pid < 0) { perror("Fork failed"); exit(1); }



        if (pid == 0) {

            close(fd_p2c[1]); close(fd_c2p[0]);

            child_process_logic(fd_p2c[0], fd_c2p[1], initial_burst, initial_p);

            exit(0);

        } else {

            close(fd_p2c[0]); close(fd_c2p[1]);

            pcbs[i].pid = pid;

            pcbs[i].pipe_fd_read = fd_c2p[0];

            pcbs[i].pipe_fd_write = fd_p2c[1];

            pcbs[i].state = STATE_READY;

            pcbs[i].remaining_quantum = tq;

            pcbs[i].io_wait_time = 0;

            

            pcbs[i].initial_priority = initial_p;

            pcbs[i].priority = initial_p;

            pcbs[i].continuous_cpu_ticks = 0;



            pcbs[i].creation_time = current_global_time;

            pcbs[i].termination_time = 0;

            pcbs[i].total_waiting_time = 0;

            pcbs[i].total_cpu_burst = initial_burst;

        }

    }



    printf("[KERNEL] Waiting for children init...\n"); // 문구 축소

    for(int i=0; i<NUM_CHILDREN; i++) {

        int msg;

        if (read(pcbs[i].pipe_fd_read, &msg, sizeof(msg)) <= 0 || msg != MSG_READY) { 

            fprintf(stderr, "Child %d init read error. Simulation aborted.\n", i);

            exit(1);

        }

    }

    printf("[KERNEL] All children ready. Starting simulation.\n"); // 불필요한 \n 제거



    parent_process_logic(tq);



    return 0;

}



void child_process_logic(int read_fd, int write_fd, int initial_burst, int initial_p) {

    sigset_t mask;

    int sig;



    sigemptyset(&mask);

    sigaddset(&mask, SIGUSR1);

    if (sigprocmask(SIG_BLOCK, &mask, NULL) == -1) {

        perror("sigprocmask");

        exit(1);

    }



    int cpu_burst = initial_burst;

    int msg;

    

    msg = MSG_READY;

    write(write_fd, &msg, sizeof(msg));



    while (1) {

        sigwait(&mask, &sig); 

        

        if (sig != SIGUSR1) continue;



        cpu_burst--;



        if (cpu_burst > 0) {

            msg = MSG_TICK_DONE;

            write(write_fd, &msg, sizeof(msg));

        } else {

            int action = rand() % 2; 

            if (action == 0) {

                msg = MSG_TERMINATE;

                write(write_fd, &msg, sizeof(msg));

                exit(0);

            } else {

                msg = MSG_IO_REQ;

                write(write_fd, &msg, sizeof(msg));

                cpu_burst = (rand() % 10) + 1;

            }

        }

    }

}



void parent_process_logic(int time_quantum_setting) {

    int current_idx = 0; 

    int last_running_idx = -1; 



    while (processes_alive > 0) {

        current_global_time++;



        for (int i = 0; i < NUM_CHILDREN; i++) {

            PCB *p = &pcbs[i];



            if (p->state == STATE_SLEEP) {

                p->io_wait_time--;

                if (p->io_wait_time <= 0) {

                    p->state = STATE_READY;

                    if (p->priority > MIN_PRIORITY) p->priority--; 

                }

            } else if (p->state == STATE_READY) {

                p->total_waiting_time++;

            }

        }



        int any_quantum_left = 0;

        for (int i = 0; i < NUM_CHILDREN; i++) {

            if (pcbs[i].state != STATE_DONE && pcbs[i].remaining_quantum > 0) {

                any_quantum_left = 1;

                break;

            }

        }

        if (!any_quantum_left) {

            for (int i = 0; i < NUM_CHILDREN; i++) {

                if (pcbs[i].state != STATE_DONE) 

                    pcbs[i].remaining_quantum = time_quantum_setting;

            }

        }



        int target_idx = -1;

        int highest_priority = MAX_PRIORITY + 1;



        for (int i = 0; i < NUM_CHILDREN; i++) {

            if (pcbs[i].state == STATE_READY && pcbs[i].remaining_quantum > 0) {

                if (pcbs[i].priority < highest_priority) {

                    highest_priority = pcbs[i].priority;

                }

            }

        }

        

        if (highest_priority <= MAX_PRIORITY) {

            for (int i = 0; i < NUM_CHILDREN; i++) {

                int try_idx = (current_idx + i) % NUM_CHILDREN;

                if (pcbs[try_idx].state == STATE_READY && pcbs[try_idx].remaining_quantum > 0 && pcbs[try_idx].priority == highest_priority) {

                    target_idx = try_idx;

                    current_idx = (target_idx + 1) % NUM_CHILDREN;

                    break;

                }

            }

        }



        if (target_idx != -1) {

            PCB *p = &pcbs[target_idx];

            

            if (last_running_idx != -1 && last_running_idx != target_idx) {

                context_switch_count++;

                pcbs[last_running_idx].continuous_cpu_ticks = 0;

            }

            last_running_idx = target_idx;

            

            p->state = STATE_RUNNING;

            p->continuous_cpu_ticks++;

            

            if (p->continuous_cpu_ticks >= time_quantum_setting && p->priority < MAX_PRIORITY) {

                 p->priority++;

                 p->continuous_cpu_ticks = 0; 

            }



            kill(p->pid, SIGUSR1); 



            int msg;

            if (read(p->pipe_fd_read, &msg, sizeof(msg)) > 0) {

                p->remaining_quantum--;

                

                if (msg == MSG_TERMINATE) {

                    p->state = STATE_DONE;

                    p->termination_time = current_global_time;

                    processes_alive--;

                    waitpid(p->pid, NULL, 0);

                    close(p->pipe_fd_read); close(p->pipe_fd_write);

                } 

                else if (msg == MSG_IO_REQ) {

                    p->state = STATE_SLEEP;

                    p->io_wait_time = (rand() % 5) + 1;

                    p->continuous_cpu_ticks = 0; 

                    p->total_cpu_burst += (rand() % 10) + 1; 

                } 

                else { 

                    p->state = STATE_READY;

                }

            }

        } else {

            last_running_idx = -1;

        }

    }

    

    print_performance_analysis(time_quantum_setting, current_global_time);

}



void print_performance_analysis(int tq, int total_ticks) {

    

    printf("\n=== Complete ===\n"); // 문구 축소 및 상단 여백 최소화

    printf("TQ: %d | Ticks: %d | Ctx Switches: %d\n", tq, total_ticks, context_switch_count);

    

    int total_cpu_burst_sum = 0;

    for(int i=0; i<NUM_CHILDREN; i++) {

        total_cpu_burst_sum += pcbs[i].total_cpu_burst;

    }

    

    double cpu_utilization = (double)total_cpu_burst_sum / total_ticks * 100.0;

    printf("CPU Utilization: %.2f%%\n", cpu_utilization);

    

    // Detailed Metrics 섹션 여백 제거

    printf("--- Metrics ---\n"); 

    printf("| PID | Burst | P(I/F) | Wait Time | TAT | NTAT |\n");

    printf("--------------------------------------------------\n");



    double avg_wait_time = 0;

    double avg_tat = 0;

    double avg_ntat = 0;

    

    for (int i = 0; i < NUM_CHILDREN; i++) {

        PCB *p = &pcbs[i];

        

        int tat = p->termination_time - p->creation_time;

        double ntat = (p->total_cpu_burst > 0) ? (double)tat / p->total_cpu_burst : 0.0;

        

        printf("| %3d | %5d | %2d/%2d | %9d | %3d | %4.2f |\n", 

            p->pid, 

            p->total_cpu_burst, 

            p->initial_priority, 

            p->priority, 

            p->total_waiting_time, 

            tat, 

            ntat

        );



        avg_wait_time += p->total_waiting_time;

        avg_tat += tat;

        avg_ntat += ntat;

    }

    

    printf("--------------------------------------------------\n");

    // Summary Statistics 섹션 여백 최소화

    printf("--- Summary ---\n");

    printf("Avg Wait Time: %.2f ticks\n", avg_wait_time / NUM_CHILDREN);

    printf("Avg Turnaround Time: %.2f ticks\n", avg_tat / NUM_CHILDREN);

    printf("Avg Normalized TAT: %.2f\n", avg_ntat / NUM_CHILDREN);

}
