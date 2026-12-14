# 절대 감각 테스트 — 구현 요약 보고서

온디바이스 AI SW 개발 2기 · 한성현 · 2026-12-14

## 1. 프로젝트

- 프로젝트 이름: 절대 감각 테스트
- 부저로 들려준 음을 듣고, 초음파 센서 앞의 거리로 그 음을 맞히는 게임이다.
- 제한 시간은 30초이고, 남은 시간은 노란색 LED가 점점 빨리 깜빡이는 것으로 표현한다.
- 대상 보드는 라즈베리파이 5이며, LED·스위치·초음파 센서·부저를 각각 플랫폼 디바이스 드라이버로 제어한다.

## 2. 사용한 부품 목록

| 부품 | 수량 | 용도 |
|---|---|---|
| 라즈베리파이 5 | 1EA | 메인 보드 |
| 초음파 센서 (HC-SR04) | 1EA | 거리 측정 |
| 부저 | 1EA | 문제 음, 오답 음, 결과 음악 재생 |
| LED (초록, 빨강, 노랑) | 3EA | 정답, 오답, 남은 시간 표시 |
| 택트 스위치 (Start, Check) | 2EA | 게임 시작, 거리 확인 |
| 330Ω 저항 | 4EA | LED 3개의 전류 제한용 3EA + 부저 쪽 1EA |
| 10kΩ 저항 | 2EA | 스위치 2개의 풀업용 |
| 1kΩ 저항 | 3EA | 초음파 센서 Echo(5V)를 3.3V로 낮추는 분압용 |
| 0.1µF 콘덴서 | 2EA | 스위치 2개와 병렬 연결 (pinmap.md 기준) |

## 3. 회로도 구성

그림 1은 circuit.drawio와 pinmap.md를 기준으로 다시 그린 회로도이다. [ ] 안의 숫자는 40핀 헤더의 물리 핀 번호이고, 색이 칠해진 핀이 이 프로젝트에서 쓰는 핀이다. 부품 위치는 보기 좋게 정리한 것으로 실제 브레드보드에 꽂은 위치와는 다르다.

![그림 1. 회로도](circuit.png)

*그림 1. 회로도*

### 3.1 사용 핀

| 용도 | GPIO(BCM) | 물리 핀 | 방향 | 비고 |
|---|---|---|---|---|
| 초록색 LED | GPIO 21 | 40 | 출력 | 정답 표시 |
| 빨간색 LED | GPIO 20 | 38 | 출력 | 오답 표시 |
| 노란색 LED | GPIO 16 | 36 | 출력 | 남은 시간 표시 |
| Start 스위치 | GPIO 26 | 37 | 입력 | falling edge 인터럽트 |
| Check 스위치 | GPIO 19 | 35 | 입력 | falling edge 인터럽트 |
| 부저 | GPIO 18 | 12 | 출력 | PWM0 채널 2 |
| 초음파 Trigger | GPIO 27 | 13 | 출력 | 10us 펄스 |
| 초음파 Echo | GPIO 22 | 15 | 입력 | rising + falling edge 인터럽트 |
| 초음파 센서 전원 | 5V | 2 | 전원 | 3.3V 전원과 섞이지 않게 직접 연결 |
| 그 외 부품 전원 | 3.3V | 1 | 전원 | 스위치 풀업 |
| GROUND | GND | 34, 39 | 접지 |  |

### 3.2 부품별 연결

| 부품 | 연결 | 비고 |
|---|---|---|
| LED 3개 | GPIO → 330Ω → LED → GND | 핀에 1을 쓰면 켜짐 |
| 스위치 2개 | 3.3V → 10kΩ → GPIO, GPIO → 스위치 → GND, 스위치와 병렬로 0.1µF | 평소 HIGH, 누르면 LOW |
| 부저 | GPIO 18 → 330Ω → 부저 → GND | PWM으로 주파수 제어 |
| 초음파 Trig | GPIO 27에 직접 연결 |  |
| 초음파 Echo | Echo → 1kΩ → GPIO 22, GPIO 22 → 2kΩ(1kΩ 2개 직렬) → GND | 5V × 2/3 = 3.33V |
| 초음파 전원 | VCC는 5V(물리 핀 2), GND는 GND |  |

![그림 2. 실제 배선 사진](wiring_photo.jpg)

*그림 2. 실제 배선 사진*

## 4. 순서도

그림 3은 `App_MainGame.c`의 흐름이다. main 프로세스는 Start 스위치를 기다렸다가 판마다 Play 프로세스를 만들고, Play 프로세스는 30초 안에 Check 스위치로 잰 거리가 문제 음의 구간에 드는지 판정한다. 점선은 프로세스 사이의 생성과 종료를 뜻한다.

![그림 3. 게임 순서도](flowchart.png)

*그림 3. 게임 순서도*

### 4.1 음과 거리 구간

| 음 | 주파수(Hz) | 거리 구간(cm) |
|---|---|---|
| 도 | 262 | 0 ~ 5 |
| 레 | 294 | 5 ~ 10 |
| 미 | 330 | 10 ~ 15 |
| 파 | 349 | 15 ~ 20 |
| 솔 | 392 | 20 ~ 25 |
| 라 | 440 | 25 ~ 30 |
| 시 | 494 | 30 ~ 35 |

거리는 Echo 펄스 폭(us)을 58로 나눈 값(cm)이다. 구간 값은 `App_MainGame.c`의 `Min_Distance[]`, `Max_Distance[]` 기준이다.

### 4.2 점수

- 성공하면 100점에서 시작해 걸린 시간과 오답 횟수만큼 깎는다.
- 시간 감점: 30초에 걸쳐 최대 50점. 오답 감점: 1회당 10점. 성공 시 최저 10점.
- 시간 초과는 0점이다.
- 예: 9초 만에 여섯 번째 누름에서 정답이면 100 − 15 − 50 = 35점이다.

## 5. 필수 기술

### 5.1 프로세스

- main → Play 프로세스 (`App_MainGame.c` 152행): Start 스위치가 눌린 뒤 한 판의 게임(음 재생, 스위치 확인, 거리 판정, 결과 표시)을 맡는다. main은 `waitpid()`로 Play 프로세스가 끝나기를 기다렸다가 다시 Start 대기로 돌아간다.
- Play 프로세스 → LED Timer 프로세스 (`App_MainGame.c` 219행): `ioctl(MY_IOCTL_CMD_TIMER_START)`를 호출해 30초 동안 블록된다. 이 프로세스가 끝났다는 것이 곧 "30초 경과"이고, Play 프로세스는 `waitpid(WNOHANG)`로 확인한다.

### 5.2 시그널

- `kill(led_timer_pid, SIGKILL)` (`App_MainGame.c` 253행): 30초 안에 정답을 맞히면 Play 프로세스가 LED Timer 프로세스에 SIGKILL을 보내 타이머를 끝낸다.
- 드라이버 쪽에서는 `wait_event_interruptible()`로 잠들어 있던 ioctl이 이 시그널로 깨어나고, 커널 타이머를 정리한 뒤 노란색 LED를 끈다.

### 5.3 스레드

- `pthread_create()` / `pthread_join()` (`App_MainGame.c` 130행, 138행): Start 스위치를 기다리는 일을 스레드 `thread_wait_start_switch()`에 맡긴다.
- 스레드는 `ioctl(MY_IOCTL_CMD_START_SWITCH)`에서 스위치가 눌릴 때까지 잠들고, main은 `pthread_join()`으로 스레드가 끝나기를 기다린다.

## 6. 추가 기술

### 6.1 Device_distance.c — 지연된 작업 (커널 타이머와 local work queue)

- 커널 타이머 `measure_timer_handler()`: 0.1초마다 거리 측정을 요청하고, 핸들러 안에서 `mod_timer()`로 다시 예약한다.
- local work queue `measure_work_handler()`: 실제 측정을 맡는다. Trigger 펄스를 낸 뒤 Echo를 최대 80ms 기다린다.
- 커널 타이머 핸들러는 인터럽트 문맥이라 잠들 수 없으므로, Echo를 기다리는 일은 work queue(프로세스 문맥)에서 한다.

### 6.2 Device_distance.c — 커널 동기화 (스핀락)

- 스핀락 `dist_lock`이 보호하는 변수: `my_flag`, `isr_count`, `dist_us`, `dist_latest_us`
- Echo 인터럽트 핸들러(rising + falling edge): `spin_lock()`
- work queue 핸들러: `spin_lock_irqsave()`
- ioctl(거리 읽기): `spin_lock_irqsave()`

### 6.3 Device_led.c — 커널 타이머

- `led_timer_handler()`가 노란색 LED를 2초 → 1초 → 0.5초 간격으로 깜빡이고, 30초가 지나면 대기 중인 ioctl을 깨운다.
- 중간에 정답을 맞히면 `wait_event_interruptible()`로 잠들어 있던 ioctl이 시그널로 깨어나 타이머를 종료한다.

## 7. 실행 방법

### 7.1 빌드

```
make
dtc -@ -I dts -O dtb -o my-led.dtbo my-led-overlay.dts
dtc -@ -I dts -O dtb -o my-switch.dtbo my-switch-overlay.dts
dtc -@ -I dts -O dtb -o my-buzzer.dtbo my-buzzer-overlay.dts
dtc -@ -I dts -O dtb -o my-distance.dtbo my-distance-overlay.dts
```

### 7.2 디바이스 트리 오버레이 적용

```
sudo dtoverlay -d . my-led
sudo dtoverlay -d . my-switch
sudo dtoverlay -d . my-buzzer
sudo dtoverlay -d . my-distance
```

### 7.3 모듈 적재

```
sudo insmod Device_led.ko
sudo insmod Device_switch.ko
sudo insmod Device_buzzer.ko
sudo insmod Device_distance.ko
```

### 7.4 장치 파일 생성

```
sudo mknod /dev/myled1 c 120 0
sudo mknod /dev/myled2 c 120 1
sudo mknod /dev/myled3 c 120 2
sudo mknod /dev/myswitch1 c 120 3
sudo mknod /dev/myswitch2 c 120 4
sudo mknod /dev/mydistance c 120 5
sudo mknod /dev/mybuzzer c 120 8
```

### 7.5 실행

```
sudo ./GameofDistance
```

### 7.6 정리

```
sudo rmmod Device_led
sudo rmmod Device_switch
sudo rmmod Device_buzzer
sudo rmmod Device_distance

sudo rm -f /dev/myled1
sudo rm -f /dev/myled2
sudo rm -f /dev/myled3
sudo rm -f /dev/myswitch1
sudo rm -f /dev/myswitch2
sudo rm -f /dev/mybuzzer
sudo rm -f /dev/mydistance
```

## 8. 커널 Log

한 판(오답 1회 후 정답)을 진행하는 동안의 커널 로그이다. `//`로 시작하는 줄은 설명이다.

```
// Start Switch 대기 및 Start Switch 활성화, Measure Switch 비활성화
[ 3105.978534] Device_switch: MY_IOCTL_CMD_IRQ_START_ENABLE
[ 3105.978535] Device_switch: MY_IOCTL_CMD_IRQ_MEASURE_DISABLE
[ 3105.978588] Device_switch: Waiting Key Event !!!

// Start Switch Interrupt 발생 및 인터럽트 OFF 진행
[ 3107.423520] key_start_Interrupte: key_start_isr():
[ 3107.423524] Device_switch: Key Event OK !!!
[ 3107.423722] Device_switch: MY_IOCTL_CMD_IRQ_START_DISABLE
[ 3107.423729] Device_led: ioctl (minor = 0)
[ 3107.423731] Device_led: MY_IOCTL_CMD_START_LED

// Play 부분에서 읽는 파일
[ 3112.541318] Device_led: device_open (minor = 1)
[ 3112.541330] Device_switch: device_open (minor = 4)
[ 3112.541335] Device_distance: device_open (minor = 5)
[ 3112.541340] Device_buzzer: device_open (minor = 8)

// 2초 동안 랜덤 부저 발생 및 Measure Switch Interrupt 활성화
[ 3112.541410] Device_buzzer: ioctl (minor = 8)
[ 3112.541413] Device_buzzer: MY_IOCTL_CMD_BUZZER_ON(440 Hz)
[ 3114.541491] Device_buzzer: ioctl (minor = 8)
[ 3114.541498] Device_buzzer: MY_IOCTL_CMD_BUZZER_OFF
[ 3114.541581] Device_switch: MY_IOCTL_CMD_IRQ_MEASURE_ENABLE

// 30초 LED Timer 동작 시작
[ 3114.541766] Device_led: device_open (minor = 2)
[ 3114.541773] Device_led: ioctl (minor = 2)
[ 3114.541775] MY_IOCTL_CMD_TIMER_START: Timer Start Execute

// Measure Switch 동작 및 정답이 아닐 경우
[ 3116.816292] key_measure_isr: key_measure_isr():
[ 3116.816307] Device_distance: MY_IOCTL_CMD_GET_DIST
[ 3116.816330] Device_led: ioctl (minor = 1)
[ 3116.816332] Device_led: MY_IOCTL_CMD_RED_LED_ON
[ 3116.816334] Device_buzzer: ioctl (minor = 8)
[ 3116.816335] Device_buzzer: MY_IOCTL_CMD_BUZZER_ON(330 Hz)
[ 3117.066404] Device_buzzer: ioctl (minor = 8)
[ 3117.066409] Device_buzzer: MY_IOCTL_CMD_BUZZER_OFF

// Measure Switch 동작 및 정답일 경우
[ 3123.707016] key_measure_isr: key_measure_isr():
[ 3123.707021] Device_distance: MY_IOCTL_CMD_GET_DIST
[ 3123.707036] MY_IOCTL_CMD_TIMER_START: interrupted
[ 3123.707110] Device_led: device_release
[ 3123.707150] Device_led: ioctl (minor = 1)
[ 3123.707152] Device_led: MY_IOCTL_CMD_RED_LED_OFF
[ 3123.707154] Device_led: ioctl (minor = 1)
[ 3123.707154] Device_led: MY_IOCTL_CMD_YELLOW_LED_ON
[ 3123.707155] Device_led: ioctl (minor = 1)
[ 3123.707156] Device_led: MY_IOCTL_CMD_GREEN_LED_ON
[ 3123.707158] Device_buzzer: ioctl (minor = 8)
[ 3123.707159] Device_buzzer: MY_IOCTL_CMD_BUZZER_ON(262 Hz)
[ 3123.857222] Device_buzzer: ioctl (minor = 8)
[ 3123.857225] Device_buzzer: MY_IOCTL_CMD_BUZZER_OFF
[ 3123.887288] Device_buzzer: ioctl (minor = 8)
[ 3123.887290] Device_buzzer: MY_IOCTL_CMD_BUZZER_ON(330 Hz)
[ 3124.037352] Device_buzzer: ioctl (minor = 8)
[ 3124.037353] Device_buzzer: MY_IOCTL_CMD_BUZZER_OFF
[ 3124.067415] Device_buzzer: ioctl (minor = 8)
[ 3124.067417] Device_buzzer: MY_IOCTL_CMD_BUZZER_ON(392 Hz)
[ 3124.217480] Device_buzzer: ioctl (minor = 8)
[ 3124.217482] Device_buzzer: MY_IOCTL_CMD_BUZZER_OFF
[ 3124.247544] Device_buzzer: ioctl (minor = 8)
[ 3124.247545] Device_buzzer: MY_IOCTL_CMD_BUZZER_ON(523 Hz)
[ 3124.697616] Device_buzzer: ioctl (minor = 8)
[ 3124.697621] Device_buzzer: MY_IOCTL_CMD_BUZZER_OFF
[ 3126.727749] Device_led: ioctl (minor = 1)
[ 3126.727753] Device_led: MY_IOCTL_CMD_YELLOW_LED_OFF
[ 3126.727755] Device_led: ioctl (minor = 1)
[ 3126.727756] Device_led: MY_IOCTL_CMD_GREEN_LED_OFF

// Play Process 파일 Close로 정리
[ 3126.727761] Device_led: device_release
[ 3126.727764] Device_switch: device_release
[ 3126.727766] Device_buzzer: device_release
[ 3126.727768] Device_distance: device_release

// 게임 재시작을 위해 Start Switch 대기
[ 3126.727902] Device_led: ioctl (minor = 0)
[ 3126.727905] Device_led: MY_IOCTL_CMD_WAIT_LED
[ 3126.727907] Device_switch: MY_IOCTL_CMD_IRQ_START_ENABLE
[ 3126.727911] Device_switch: MY_IOCTL_CMD_IRQ_MEASURE_DISABLE
[ 3126.727954] Device_switch: Waiting Key Event !!!
```

## 9. Main Log

같은 흐름에서 응용프로그램이 터미널에 출력한 내용이다.

```
// Start Switch 대기
[9233] waiting to join with a push start switch
// Start Switch 눌림
start switch is OK
// Scale 별 거리 안내
도 is 0 cm ~ 5 cm
레 is 5 cm ~ 10 cm
미 is 10 cm ~ 15 cm
파 is 15 cm ~ 20 cm
솔 is 20 cm ~ 25 cm
라 is 25 cm ~ 30 cm
시 is 30 cm ~ 35 cm
// 랜덤 Scale 2초 발생
Playing 2 second!!!
// 발생한 Scale 안내 및 게임 시작
This scale is 라 !!! Let's Find Distance
// 정답이 아닐 경우
Not Match Scale !!! Distance is 13.051724 cm !!!
// 정답인 경우
Success (push 6, 9 s) score: 35
// 게임 재시작을 위해 Start Switch 대기로 복귀
[9233] waiting to join with a push start switch
```
