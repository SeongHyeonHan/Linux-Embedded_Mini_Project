#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include <syslog.h>
#include <sys/types.h>
#include <sys/syscall.h>
#include <pthread.h>
#include <time.h>
#include <sys/wait.h>
#include <signal.h>
#include "my_ioctl.h"

#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define DEV_NAME_LED_START "/dev/myled1"
#define DEV_NAME_SWITCH_START "/dev/myswitch1"
#define DEV_NAME_LED_PLAY "/dev/myled2"
#define DEV_NAME_SWITCH_PLAY "/dev/myswitch2"
#define DEV_NAME_BUZZER "/dev/mybuzzer"
#define DEV_NAME_DISTANCE "/dev/mydistance"
#define DEV_NAME_LED_TIMER "/dev/myled3"

static const int scale[] = {262, 294, 330, 349, 392, 440, 494};
static const char *scale_korean[] = {"도", "레", "미", "파", "솔", "라", "시"};
static const int Min_Distance[] = {0, 5, 10, 15, 20, 25, 30};
static const int Max_Distance[] = {5, 10, 15, 20, 25, 30, 35};
static int push_count = 0;

#define TIME_LIMIT_SEC 30.0
#define SCORE_MAX 100
#define SCORE_TIME_MAX_PENALTY 50 // 30초를 다 쓰면 깎이는 점수
#define SCORE_PUSH_PENALTY 10	  // 오답 1회당 깎이는 점수
#define SCORE_MIN 10			  // 성공 시 최저 점수

// =====================================================================
// 노래 재생
struct note
{
	int freq;
	int ms;
};
static const struct note song_success[] = {{262, 150}, {330, 150}, {392, 150}, {523, 450}};
static const struct note song_timeout[] = {{392, 300}, {330, 300}, {262, 600}};

static void play_song(int fd, const struct note *song, int count)
{
	int i;
	for (i = 0; i < count; i++)
	{
		ioctl(fd, MY_IOCTL_CMD_BUZZER_ON, &song[i].freq);
		usleep(song[i].ms * 1000);
		ioctl(fd, MY_IOCTL_CMD_BUZZER_OFF);
		usleep(30000);
	}
}
// =====================================================================

// =====================================================================
// 점수 연산
static int calc_score(double sec, int pushes)
{
	int score = SCORE_MAX;

	score -= (int)(sec / TIME_LIMIT_SEC * SCORE_TIME_MAX_PENALTY);
	score -= (pushes - 1) * SCORE_PUSH_PENALTY;
	if (score < SCORE_MIN)
		score = SCORE_MIN;
	return score;
}
// =====================================================================

void *thread_wait_start_switch(void *arg)
{
	ioctl(*((int *)arg), MY_IOCTL_CMD_START_SWITCH);
	printf("start switch is OK\n");
	pthread_exit(NULL);
}

int main(int argc, char *argv[])
{
	pid_t parent_pid = getpid();
	pthread_t thread_id;
	void *thread_ret;

	pid_t play_pid;
	pid_t led_timer_pid;

	int ret;
	int start_flag = 0;


	int fd_led_start;
	int fd_switch_start;

	int play_status = 0;

	if (argc != 1)
	{
		printf("usage: %s\n", argv[0]);
		return EXIT_FAILURE;
	}

	// ==============================================================================
	// 1. Start Switch가 눌릴 때 까지 대기 진행 -> 대기는 스레드가 대신 진행
	// 2. Switch가 눌리면 LED를 5번 깜빡이고 본 게임 시작 전이라고 알림
	fd_led_start = open(DEV_NAME_LED_START, O_RDWR);
	if (fd_led_start == -1)
	{
		printf("[%d]apptest: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
		return EXIT_FAILURE;
	}
	fd_switch_start = open(DEV_NAME_SWITCH_START, O_RDWR);
	if (fd_switch_start == -1)
	{
		printf("[%d]apptest: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
		return EXIT_FAILURE;
	}

	for (;;)
	{
		if (start_flag == 0)
		{
			ioctl(fd_led_start, MY_IOCTL_CMD_WAIT_LED);
			// 누름 방지
			ioctl(fd_switch_start, MY_IOCTL_CMD_IRQ_START_ENABLE);
			ioctl(fd_switch_start, MY_IOCTL_CMD_IRQ_MEASURE_DISABLE);
			ret = pthread_create(&thread_id, NULL, thread_wait_start_switch, (void *)&fd_switch_start);
			if (ret != 0)
			{
				printf("[%d] error: %d (%d)\n", parent_pid, ret, __LINE__);
				return EXIT_FAILURE;
			}

			printf("[%d] waiting to join with a push start switch\n", parent_pid);
			ret = pthread_join(thread_id, &thread_ret);
			if (ret != 0)
			{
				printf("[%d]error: %d (%d)\n", parent_pid, ret, __LINE__);
				return EXIT_FAILURE;
			}
			// 누름 방지
			ioctl(fd_switch_start, MY_IOCTL_CMD_IRQ_START_DISABLE);
			ioctl(fd_led_start, MY_IOCTL_CMD_START_LED);
			start_flag = 1;
		}
		// ==============================================================================
		else
		{
			play_pid = fork();
			if (play_pid == -1)
			{
				printf("[%d] error: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
				return EXIT_FAILURE;
			}
			//=============================================================================
			// Play 프로세스 구간
			if (play_pid == 0)
			{
				int fd_led_play;
				int fd_switch_play;
				int fd_distance_play;
				int fd_buzzer_play;

				pid_t wait_led_pid = 0;
				int led_status = 0;

				int us_time;
				float dist;

				int i;
				int idx;
				int success = 0;

				fd_led_play = open(DEV_NAME_LED_PLAY, O_RDWR);
				if (fd_led_play == -1)
				{
					printf("[%d]apptest: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
					return EXIT_FAILURE;
				}
				fd_switch_play = open(DEV_NAME_SWITCH_PLAY, O_RDWR | O_NONBLOCK);
				if (fd_switch_play == -1)
				{
					printf("[%d]apptest: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
					return EXIT_FAILURE;
				}
				fd_distance_play = open(DEV_NAME_DISTANCE, O_RDWR);
				if (fd_distance_play == -1)
				{
					printf("[%d]apptest: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
					return EXIT_FAILURE;
				}
				fd_buzzer_play = open(DEV_NAME_BUZZER, O_RDWR);
				if (fd_buzzer_play == -1)
				{
					printf("[%d]apptest: %s (%d)\n", parent_pid, strerror(errno), __LINE__);
					return EXIT_FAILURE;
				}
				for (i = 0; i < ARRAY_SIZE(scale); i++)
				{
					printf("%s is %d cm ~ %d cm\n", scale_korean[i], Min_Distance[i], Max_Distance[i]);
				}
				srand(time(NULL));
				idx = rand() % ARRAY_SIZE(scale);

				printf("Playing 2 second!!!\n");
				ret = ioctl(fd_buzzer_play, MY_IOCTL_CMD_BUZZER_ON, &scale[idx]);
				sleep(2);
				ret = ioctl(fd_buzzer_play, MY_IOCTL_CMD_BUZZER_OFF);

				printf("This scale is %s !!! Let's Find Distance\n", scale_korean[idx]);
				ioctl(fd_switch_start, MY_IOCTL_CMD_IRQ_MEASURE_ENABLE);
				ioctl(fd_switch_play, MY_IOCTL_CMD_SET_START_TIME);
				//=============================================================================
				// Play 프로세스는 지속적으로 값을 받으면서 Play 진행 필요
				// 스레드로 할 경우 Join을 해야되서 fork로 별도 프로세스 생성하여 LED Timer를 설정
				led_timer_pid = fork();
				if (led_timer_pid == -1)
				{
					printf("[%d] error: %s (%d)\n", led_timer_pid, strerror(errno), __LINE__);
					return EXIT_FAILURE;
				}
				//=============================================================================
				// LED Timer 프로세스 구간
				if (led_timer_pid == 0)
				{
					int fd_led_timer;
					fd_led_timer = open(DEV_NAME_LED_TIMER, O_RDWR);
					if (fd_led_timer == -1)
					{
						printf("[%d]apptest: %s (%d)\n", getppid(), strerror(errno), __LINE__);
						exit(EXIT_FAILURE);
					}
					ioctl(fd_led_timer, MY_IOCTL_CMD_TIMER_START);
					close(fd_led_timer);
					exit(EXIT_SUCCESS);
				}
				//=============================================================================
				// LED Timer를 기다리는 구간
				while (wait_led_pid <= 0)
				{
					if (ioctl(fd_switch_play, MY_IOCTL_CMD_MEASURE_SWITCH) == 1)
					{
						push_count++;
						ioctl(fd_distance_play, MY_IOCTL_CMD_GET_DIST_MAIN, &us_time);
						dist = us_time / 58.0;
						if ((Min_Distance[idx] <= dist) && (dist <= Max_Distance[idx]))
						{
							success = 1;
							ioctl(fd_switch_play, MY_IOCTL_CMD_SET_END_TIME);
							kill(led_timer_pid, SIGKILL);
							waitpid(led_timer_pid, &led_status, 0); // while을 한 번더 돌지 않도록 설정
							break;
						}
						else
						{
							printf("Not Match Scale !!! Distance is %f cm !!!\n", us_time / 58.0);
							ioctl(fd_led_play, MY_IOCTL_CMD_RED_LED_ON);
							for (i = 0; i < ARRAY_SIZE(scale); i++)
							{
								if ((Min_Distance[i] <= dist) && (dist <= Max_Distance[i]))
								{
									ret = ioctl(fd_buzzer_play, MY_IOCTL_CMD_BUZZER_ON, &scale[i]);
									usleep(250000);
									ret = ioctl(fd_buzzer_play, MY_IOCTL_CMD_BUZZER_OFF);
									break;
								}
							}
						}
						usleep(10000);
						wait_led_pid = waitpid(led_timer_pid, &led_status, WNOHANG);
					}
				}
				if (success)
				{
					int sec;
					ioctl(fd_switch_play, MY_IOCTL_CMD_GET_TAKE_TIME, &sec);
					printf("Success (push %d, %d s) score: %d\n", push_count, sec, calc_score(sec, push_count));

					ioctl(fd_led_play, MY_IOCTL_CMD_RED_LED_OFF);
					ioctl(fd_led_play, MY_IOCTL_CMD_YELLOW_LED_ON);
					ioctl(fd_led_play, MY_IOCTL_CMD_GREEN_LED_ON);
					play_song(fd_buzzer_play, song_success, ARRAY_SIZE(song_success));
					sleep(2);
					ioctl(fd_led_play, MY_IOCTL_CMD_YELLOW_LED_OFF);
					ioctl(fd_led_play, MY_IOCTL_CMD_GREEN_LED_OFF);
				}
				else
				{
					printf("Time Limit! score: 0\n");
					ioctl(fd_led_play, MY_IOCTL_CMD_YELLOW_LED_ON);
					ioctl(fd_led_play, MY_IOCTL_CMD_RED_LED_ON);
					play_song(fd_buzzer_play, song_timeout, ARRAY_SIZE(song_timeout));
					sleep(2);
					ioctl(fd_led_play, MY_IOCTL_CMD_YELLOW_LED_OFF);
					ioctl(fd_led_play, MY_IOCTL_CMD_RED_LED_OFF);
				}

				push_count = 0;
				close(fd_led_play);
				close(fd_switch_play);
				close(fd_buzzer_play);
				close(fd_distance_play);
				return EXIT_SUCCESS;
			}
			//=============================================================================
			// Play Process를 기다리는 구간
			waitpid(play_pid, &play_status, 0);
			start_flag = 0;
		}
	}
	printf("[%d] thread end\n", parent_pid);
	return EXIT_SUCCESS;
}