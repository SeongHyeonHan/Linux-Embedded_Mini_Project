#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <sys/ioctl.h>
#include "my_ioctl.h"

#define DEV_NAME_DISTANCE "/dev/mydistance"
#define LOG_NAME "dist.log"

int main(void)
{
	int fd;
	int us;
	FILE *fp;

	fd = open(DEV_NAME_DISTANCE, O_RDWR);
	if (fd == -1)
	{
		printf("dist_logger: %s (%d)\n", strerror(errno), __LINE__);
		return EXIT_FAILURE;
	}
	fp = fopen(LOG_NAME,  "a");
	if (fp == NULL)
	{
		printf("dist_logger: %s (%d)\n", strerror(errno), __LINE__);
		return EXIT_FAILURE;
	}

	for (;;)
	{
		if (ioctl(fd, MY_IOCTL_CMD_GET_DIST_LOG, &us) == -1)
		{
			printf("dist_logger: %s (%d)\n", strerror(errno), __LINE__);
			break;
		}
		if (us < 0)
			fprintf(fp, "no echo\n");
		else
			fprintf(fp, "%d us, %.1f cm\n", us, us / 58.0);
		fflush(fp);     /* 바로 파일에 써야 tail -f에 보인다 */
		usleep(100000); /* 드라이버 측정 주기(0.1초)와 같게 */
	}

	fclose(fp);
	close(fd);
	return EXIT_SUCCESS;
}