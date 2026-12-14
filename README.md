<!--
====================================================================
수정 가이드
- "TODO"로 검색하면 직접 채워야 하는 곳이 모두 나온다.
- 표는 한 줄이 한 항목이다. 줄을 지우거나 복사해서 고치면 된다.
- 순서도는 mermaid 코드 블록이다. 화살표 한 줄이 연결 하나다.
- 이 주석은 GitHub 화면에 보이지 않는다. 다 고친 뒤 지워도 된다.
- 내용 기준일: 2026-12-14 (코드를 고치면 "SW 상위 설계서"도 맞춰야 한다)
====================================================================
-->

# Project-DistanceMeasureSensitiveGame

> 부저로 들려준 음을 듣고, 초음파 센서 앞의 거리로 그 음을 맞히는 게임

| 기간 | 인원 · 역할 |
|---|---|
| TODO: 2026.12.00 ~ 2026.12.00 | TODO: 0명 중 담당 역할 |

## 1. 프로젝트 개요

라즈베리 파이 5에서 디바이스 드라이버 4개(LED, 스위치, 초음파 센서, 부저)와 응용프로그램 1개로 동작하는 게임입니다.
부저가 임의의 음을 들려주면, 사용자는 30초 안에 초음파 센서 앞의 거리를 조절하고 Measure 스위치를 눌러 그 음에 해당하는 거리 구간을 맞힙니다.
남은 시간은 점점 빨리 깜빡이는 노란색 LED로 표현합니다.

## 2. 시스템 구성

### [시스템 구성](#sw-상위-설계서)

### 시스템 흐름도

<!-- 수정: 상자 문구는 큰따옴표 안만 고치면 된다. -->

**전체 흐름**

```mermaid
flowchart TD
    A["프로그램 실행<br/>전체 LED 켜짐"] --> B["Start 스위치 대기"]
    B --> C["LED 5번 점멸"]
    C --> D["거리 구간 안내 출력<br/>임의의 음 재생 2초"]
    D --> E["게임 진행 30초<br/>노란 LED 점점 빨라짐"]
    E --> G["결과 LED와 음악"]
    G --> B
```

**게임 진행 30초 구간**

```mermaid
flowchart TD
    A["스위치 확인<br/>10ms마다"] --> B{"Measure 눌림?"}
    B -- 아니오 --> T{"30초 지남?"}
    T -- 아니오 --> A
    T -- 예 --> F["시간 초과<br/>노랑·빨강 LED + 실패 음악<br/>0점"]
    B -- 예 --> C["거리 읽기<br/>us ÷ 58 = cm"]
    C --> D{"정답 구간 안?"}
    D -- 아니오 --> W["오답<br/>빨간 LED + 측정 거리의 음 0.25초"]
    W --> T
    D -- 예 --> S["성공<br/>초록·노랑 LED + 성공 음악<br/>점수 출력"]
```

### 부품 구성도

<!-- 수정: 핀을 바꾸면 pinmap.md, circuit.drawio와 함께 고친다. 괄호 안 숫자는 40핀 헤더의 물리 핀 번호다. -->

**부품**

| 부품 | 수량 | 역할 | 연결 (물리 핀) |
|---|---|---|---|
| Raspberry Pi 5 | 1 | 메인 보드 | - |
| 초음파 센서 HC-SR04 | 1 | 거리 측정 | Trigger GPIO 27 (13), Echo GPIO 22 (15), 전원 5V (2) |
| 부저 | 1 | 문제 음, 오답 음, 결과 음악 출력 | GPIO 18 (12), PWM0 채널 2 |
| LED 초록 | 1 | 정답 표시 | GPIO 21 (40) |
| LED 빨강 | 1 | 오답 표시 | GPIO 20 (38) |
| LED 노랑 | 1 | 남은 시간 표시 | GPIO 16 (36) |
| 택트 스위치 Start | 1 | 게임 시작 | GPIO 26 (37), falling edge |
| 택트 스위치 Measure(Check) | 1 | 거리 측정 | GPIO 19 (35), falling edge |

**저항 · 콘덴서**

| 소자 | 수량 | 용도 |
|---|---|---|
| 330Ω | 4 | LED 3개의 전류 제한 3개, 부저 쪽 1개 |
| 10kΩ | 2 | 스위치 2개의 풀업 (드라이버에서 내부 풀업 / 풀다운은 끔) |
| 1kΩ | 3 | 초음파 센서 Echo 분압 (1kΩ 1개 + 2개 직렬로 만든 2kΩ) |
| 0.1µF | 2 | 스위치와 병렬로 연결 (바운스 완화) |

**전원**

| 전원 | 물리 핀 | 용도 |
|---|---|---|
| 5V | 2 | 초음파 센서 |
| 3.3V | 1 | 스위치 풀업 등 그 외 부품 |
| GND | 34, 39 | 공통 접지 |

**연결 방식**

| 부품 | 연결 |
|---|---|
| LED | GPIO → 330Ω → LED → GND (핀에 1을 쓰면 켜짐) |
| 스위치 | 3.3V → 10kΩ → GPIO, GPIO → 스위치 → GND, 스위치와 병렬로 0.1µF (평소 HIGH, 누르면 LOW) |
| 부저 | GPIO 18 → 330Ω → 부저 → GND |
| 초음파 센서 Vcc | 3.3V와 섞이지 않게 2번 핀(5V)에 직접 연결 |
| 초음파 센서 Trigger | GPIO 27에 직접 연결 (센서가 3.3V를 High로 인식) |
| 초음파 센서 Echo | Echo → 1kΩ → GPIO 22, GPIO 22 → 2kΩ → GND (5V × 2/3 = 3.33V) |

- 핀맵 : [pinmap.md](pinmap.md)
- 회로도 : [circuit.drawio](circuit.drawio) (draw.io로 열어 수정)

<!-- circuit.svg는 circuit.drawio와 같은 그림이다. draw.io에서 회로도를 고치면
     파일 > 내보내기 > SVG로 circuit.svg를 다시 저장해야 아래 그림도 바뀐다. -->

![회로도](circuit.svg)

## 3. 사용 기술

`C` · `Linux Device Driver` · `Device Tree Overlay` · `Kernel Timer` · `Workqueue` · `Interrupt` · `Wait Queue` · `Spinlock` · `PWM` · `fork` · `pthread`

## 4. 동작 방식

- 시작 : 전체 LED가 켜지고 Start 스위치를 기다림

**Start 스위치**
- 누름 : LED가 5번 점멸한 뒤 터미널에 음별 거리 구간이 출력되고, 부저에서 임의의 음(도 ~ 시)이 2초간 나옴

**Measure 스위치** (30초 안에 여러 번 누를 수 있음)
- 정답 구간에서 누름 : 초록색·노란색 LED가 켜지고 성공 음악이 나오며, 터미널에 점수가 출력됨
- 정답 구간 밖에서 누름 : 빨간색 LED가 켜지고, 지금 거리에 해당하는 음이 0.25초간 나옴

**노란색 LED** (남은 시간)
- 0 ~ 10초 : 2초 간격으로 깜빡임
- 10 ~ 20초 : 1초 간격으로 깜빡임
- 20 ~ 30초 : 0.5초 간격으로 깜빡임
- 30초 경과 : 노란색 LED와 빨간색 LED가 켜지고 실패 음악이 나옴 (0점)

**종료 후**
- 음악이 끝나고 2초 뒤 다시 전체 LED가 켜지고 Start 스위치를 기다림

**점수** (성공했을 때)
- 100점에서 시작
- 걸린 시간 : 30초에 걸쳐 최대 50점 감점 (걸린 시간은 초 단위 정수)
- 오답 : 1회당 10점 감점
- 최저 점수 : 10점
- 예 : 9초, 여섯 번째 누름에 정답 → 100 − 15 − 50 = 35점

**음과 거리 구간**

<!-- 수정: App_MainGame.c의 scale[], Min_Distance[], Max_Distance[]와 같아야 한다. -->

| 음 | 주파수(Hz) | 거리 구간(cm) |
|---|---|---|
| 도 | 262 | 0 ~ 5 |
| 레 | 294 | 5 ~ 10 |
| 미 | 330 | 10 ~ 15 |
| 파 | 349 | 15 ~ 20 |
| 솔 | 392 | 20 ~ 25 |
| 라 | 440 | 25 ~ 30 |
| 시 | 494 | 30 ~ 35 |

## 5. 실행 방법

1. 라즈베리 파이 5에서 프로젝트 폴더 열기
2. 빌드 : 모듈 4개와 `GameofDistance`, `Log_Distance`가 만들어짐
   ```bash
   make
   ```
3. 디바이스 트리 오버레이 컴파일
   ```bash
   dtc -@ -I dts -O dtb -o my-led.dtbo my-led-overlay.dts
   dtc -@ -I dts -O dtb -o my-switch.dtbo my-switch-overlay.dts
   dtc -@ -I dts -O dtb -o my-buzzer.dtbo my-buzzer-overlay.dts
   dtc -@ -I dts -O dtb -o my-distance.dtbo my-distance-overlay.dts
   ```
4. 장치 파일 만들기
   ```bash
   sudo mknod /dev/myled1 c 120 0
   sudo mknod /dev/myled2 c 120 1
   sudo mknod /dev/myled3 c 120 2
   sudo mknod /dev/myswitch1 c 120 3
   sudo mknod /dev/myswitch2 c 120 4
   sudo mknod /dev/mydistance c 120 5
   sudo mknod /dev/mybuzzer c 120 8
   ```
5. 모듈과 오버레이 올리기
   ```bash
   sudo insmod Device_led.ko
   sudo insmod Device_switch.ko
   sudo insmod Device_buzzer.ko
   sudo insmod Device_distance.ko
   sudo dtoverlay -d . my-led
   sudo dtoverlay -d . my-switch
   sudo dtoverlay -d . my-buzzer
   sudo dtoverlay -d . my-distance
   ```
6. 실행
   ```bash
   sudo ./GameofDistance
   ```
7. 거리 값 확인 (선택) : 0.1초마다 측정값을 `dist.log`에 기록
   ```bash
   sudo ./Log_Distance &        # 백그라운드로 기록 시작
   tail -f dist.log             # 다른 터미널에서 실시간 확인
   sudo pkill Log_Distance      # 기록 중지
   ```

## 6. 결과

<!-- 수정: 시연 영상이나 사진 주소를 넣는다. 유튜브는 아래 형식으로 쓰면 썸네일이 보인다.
[![시연영상](https://img.youtube.com/vi/영상ID/0.jpg)](https://youtu.be/영상ID)
-->

TODO: 시연 영상 / 사진

## 7. 시행착오와 해결

<!-- 수정: 실제로 겪은 것만 남기고, 겪지 않은 줄은 지운다. 아래는 개발 중 코드 검토에서 나온 항목이다. -->

| 문제 | 원인 | 해결 |
|---|---|---|
| 드라이버를 두 개 이상 올리면 나중 것이 동작하지 않음 | 드라이버 이름, 오버레이 노드 이름, 부 번호가 서로 겹침 | 드라이버마다 `driver.name`, 노드 이름, 부 번호를 다르게 지정 |
| 거리 측정이 멈출 수 있음 | echo가 돌아오지 않으면 대기가 끝나지 않음 | `wait_event_timeout()`으로 최대 80ms만 대기 |
| 정답을 맞혀도 노란색 LED가 계속 깜빡임 | 타이머 프로세스가 kill될 때 커널 타이머가 정리되지 않음 | 시그널로 깨어나도 `timer_delete_sync()`까지 실행 |
| 스위치를 누르지 않아도 눌린 것으로 처리됨 | 논블로킹 ioctl의 리턴값 -1을 참으로 판정 | 리턴값을 `== 1`로 비교 |
| 게임 중 dmesg가 넘치고 시스템이 느려짐 | 대기 루프가 쉬지 않고 돌며 호출마다 `printk` 출력 | 루프에 `usleep(10000)` 추가, 반복 호출 경로의 `printk` 제거 |
| 다음 판이 스위치를 누르지 않아도 시작됨 | 이전에 눌린 스위치 플래그가 남아 있음 | 대기 직전에 플래그를 지우고, 쓰지 않는 구간에는 IRQ를 끔 |
| TODO | TODO | TODO |

## 8. 배운 점

<!-- 수정: 초안이다. 직접 느낀 내용으로 바꾼다. -->

1. TODO: 커널 타이머는 인터럽트 문맥이라 잠들 수 없어서, 기다림이 필요한 일은 workqueue로 넘겨야 한다는 점을 배웠습니다.
2. TODO: 응용프로그램이 종료되어도 드라이버가 시작한 타이머는 남기 때문에, 드라이버가 스스로 정리해야 한다는 점을 배웠습니다.
3. TODO

---

---

# SW 상위 설계서

## 목차

1. [파일 구성](#1-파일-구성)
2. [장치 맵](#2-장치-맵)
3. [ioctl 명령](#3-ioctl-명령)
4. [변수 설정](#4-변수-설정)
5. [함수 설정](#5-함수-설정)
6. [Timer 설정](#6-timer-설정)
7. [Interrupt 설정](#7-interrupt-설정)
8. [개발 환경](#8-개발-환경)

## 구현 목표

### 기본 구현
1. Start 스위치를 누르면 LED가 5번 점멸하고 부저에서 임의의 음이 나옴
2. Measure 스위치를 누른 순간의 거리로 정답 여부를 판정함
3. 30초 제한 시간을 커널 타이머로 세고, 노란색 LED의 점멸 간격으로 남은 시간을 표현함

### 추가 구현
1. 초음파 센서를 0.1초마다 상시 측정해, 스위치를 누르면 기다림 없이 최근 값을 읽음
2. 게임 단계에 따라 스위치 인터럽트를 켜고 꺼서, 쓰지 않는 구간의 입력을 막음
3. 성공 / 실패 음악을 재생하고, 오답일 때는 지금 거리에 해당하는 음을 들려줌
4. 걸린 시간과 오답 횟수로 점수를 계산함
5. 거리 값을 파일로 기록하는 별도 프로그램(`Log_Distance`)을 둠

---

## 1. 파일 구성

| 파일 | 역할 |
|---|---|
| `App_MainGame.c` | 게임 응용프로그램 (빌드 결과물 `GameofDistance`) |
| `App_logDistance.c` | 거리 값 기록 프로그램 (빌드 결과물 `Log_Distance`, 출력 파일 `dist.log`) |
| `Device_led.c` | LED 3개 제어, 노란색 LED 타이머 |
| `Device_switch.c` | Start / Measure 스위치 인터럽트, 걸린 시간 기록 |
| `Device_distance.c` | HC-SR04 상시 측정 |
| `Device_buzzer.c` | PWM 부저 |
| `my_ioctl.h` | 드라이버와 앱이 함께 쓰는 ioctl 명령 |
| `my-*-overlay.dts` | 디바이스 트리 오버레이 4개 |
| `Makefile` | 모듈 4개와 앱 2개 빌드 |
| `#howto.txt` | 빌드·실행 명령 모음 |

## 2. 장치 맵

주 번호는 모두 120입니다.

| 장치 파일 | 부 번호 | 드라이버 | 용도 |
|---|---|---|---|
| `/dev/myled1` | 0 | `Device_led.c` | 전체 켜기, 5번 점멸 |
| `/dev/myled2` | 1 | `Device_led.c` | 초록·빨강·노랑 개별 On / Off |
| `/dev/myled3` | 2 | `Device_led.c` | 노란색 LED 타이머 시작 |
| `/dev/myswitch1` | 3 | `Device_switch.c` | Start 스위치 대기, IRQ 켜기 / 끄기 |
| `/dev/myswitch2` | 4 | `Device_switch.c` | Measure 스위치 눌림 확인, 걸린 시간 기록 |
| `/dev/mydistance` | 5 | `Device_distance.c` | 최근 거리 값 읽기 |
| `/dev/mybuzzer` | 8 | `Device_buzzer.c` | 부저 On / Off |

| 드라이버 | `driver.name` | compatible | 오버레이 노드 |
|---|---|---|---|
| LED | `my_led` | `my-led` | `my-led@c0400d0000` |
| 스위치 | `my_switch` | `my-switch` | `my-switch@c0400d0000` |
| 거리 | `my_hcsr04` | `my-hcsr04` | `my-hcsr04@c0400d0000` |
| 부저 | `my_buzzer` | `my-buzzer` | `my-buzzer` |

## 3. ioctl 명령

| 명령 | 대상 | 동작 | 리턴 / 인자 |
|---|---|---|---|
| `MY_IOCTL_CMD_WAIT_LED` | `myled1` | 전체 LED 켬 | - |
| `MY_IOCTL_CMD_START_LED` | `myled1` | 0.5초 간격으로 5번 점멸, 꺼진 상태로 끝남 | 약 5초 뒤 리턴 |
| `MY_IOCTL_CMD_{GREEN,RED,YELLOW}_LED_{ON,OFF}` | `myled2` | LED 개별 제어 | - |
| `MY_IOCTL_CMD_TIMER_START` | `myled3` | 노란색 LED 타이머 시작 | 30초 뒤 0, 시그널이면 `-ERESTARTSYS` |
| `MY_IOCTL_CMD_START_SWITCH` | `myswitch1` | Start 스위치가 눌릴 때까지 대기 | 눌리면 0 |
| `MY_IOCTL_CMD_MEASURE_SWITCH` | `myswitch2` | Measure 스위치 눌림 확인 (논블로킹) | 눌렸으면 1, 아니면 `-EAGAIN` |
| `MY_IOCTL_CMD_IRQ_START_{ENABLE,DISABLE}` | 스위치 공통 | Start 스위치 IRQ 켜기 / 끄기 | - |
| `MY_IOCTL_CMD_IRQ_MEASURE_{ENABLE,DISABLE}` | 스위치 공통 | Measure 스위치 IRQ 켜기 / 끄기 | - |
| `MY_IOCTL_CMD_SET_START_TIME` | `myswitch2` | 게임 시작 시점의 `jiffies` 기록 | - |
| `MY_IOCTL_CMD_SET_END_TIME` | `myswitch2` | 정답 시점의 `jiffies` 기록 | - |
| `MY_IOCTL_CMD_GET_TAKE_TIME` | `myswitch2` | 걸린 시간 읽기 | `int *` : 초 단위 정수 (소수점 버림) |
| `MY_IOCTL_CMD_GET_DIST_MAIN` | `mydistance` | 최근 측정값 읽기 (게임용, 스핀락으로 보호) | `int *` : echo 폭(us), 측정 실패 시 -1 |
| `MY_IOCTL_CMD_GET_DIST_LOG` | `mydistance` | 최근 측정값 읽기 (로그용, 락과 `printk` 없음) | `int *` : echo 폭(us), 측정 실패 시 -1 |
| `MY_IOCTL_CMD_BUZZER_ON` | `mybuzzer` | 지정한 주파수로 울림 | `int *` : 주파수(Hz) |
| `MY_IOCTL_CMD_BUZZER_OFF` | `mybuzzer` | 부저 끔 | - |

---

## 4. 변수 설정

### `App_MainGame.c`

- **`scale[7]`**
  - **역할:** 문제로 낼 음의 주파수(Hz)
  - **범위:** `Global` (`static const int`)
  - **값:** `{262, 294, 330, 349, 392, 440, 494}` (도 ~ 시)

- **`scale_korean[7]`**
  - **역할:** 터미널 출력용 음 이름
  - **범위:** `Global` (`static const char *`)
  - **값:** `{"도", "레", "미", "파", "솔", "라", "시"}`

- **`Min_Distance[7]` / `Max_Distance[7]`**
  - **역할:** 음마다의 정답 거리 구간(cm)
  - **범위:** `Global` (`static const int`)
  - **값:** `{0, 5, 10, 15, 20, 25, 30}` / `{5, 10, 15, 20, 25, 30, 35}`

- **`song_success[4]` / `song_timeout[3]`**
  - **역할:** 결과 음악. 한 음은 `struct note { int freq; int ms; }`
  - **범위:** `Global` (`static const struct note`)
  - **값:** 성공 `{262,150} {330,150} {392,150} {523,450}` / 시간 초과 `{392,300} {330,300} {262,600}`

- **점수 상수**
  - **역할:** 점수 계산 기준
  - **값:** `TIME_LIMIT_SEC` 30.0, `SCORE_MAX` 100, `SCORE_TIME_MAX_PENALTY` 50, `SCORE_PUSH_PENALTY` 10, `SCORE_MIN` 10

- **`push_count`**
  - **역할:** Measure 스위치를 누른 횟수. 점수 계산에 씀
  - **범위:** `Global` (`static int`)

- **`start_flag`**
  - **역할:** 메인 루프의 단계 구분
  - **범위:** `main()` 지역
  - **값:** `0` (Start 대기 단계), `1` (게임 단계)

- **`idx`**
  - **역할:** 이번 판의 정답 음 인덱스
  - **범위:** Play 프로세스 지역
  - **값:** `0 ~ 6` (`rand() % 7`)

- **`success`**
  - **역할:** 정답 여부
  - **범위:** Play 프로세스 지역
  - **값:** `0` (시간 초과), `1` (정답)

### `Device_led.c`

- **`led_timer`**
  - **역할:** 노란색 LED 점멸용 커널 타이머. `DEFINE_TIMER()`로 선언

- **`led_timer_waitqueue`**
  - **역할:** `MY_IOCTL_CMD_TIMER_START`가 30초 동안 잠드는 대기 큐

- **`led_timer_start`**
  - **역할:** 타이머를 시작한 시점의 `jiffies`. 경과 시간 계산의 기준
  - **크기:** 8B (`unsigned long`)

- **`led_timer_done`**
  - **역할:** 30초 경과를 ioctl에 알리는 플래그
  - **값:** `0` (진행 중), `1` (30초 경과)

- **`led_yellow_state`**
  - **역할:** 노란색 LED의 현재 상태
  - **값:** `0` (꺼짐), `1` (켜짐)

### `Device_switch.c`

- **`my_start_flag`**
  - **역할:** Start 스위치 눌림 플래그 (ISR → ioctl)
  - **값:** `0` (대기), `1` (눌림)

- **`my_measure_flag`**
  - **역할:** Measure 스위치 눌림 플래그 (ISR → ioctl)
  - **값:** `0` (대기), `1` (눌림)

- **`irq_start_flag` / `irq_measure_flag`**
  - **역할:** 각 스위치 IRQ가 켜져 있는지 기록. `enable_irq()` / `disable_irq()`의 짝이 맞도록 함
  - **값:** `0` (꺼짐), `1` (켜짐, 초기값)

- **`my_startqueue`**
  - **역할:** `MY_IOCTL_CMD_START_SWITCH`가 잠드는 대기 큐

- **`irq_start_key` / `irq_measure_key`**
  - **역할:** 디바이스 트리에서 받은 IRQ 번호

- **`start_jiffies` / `end_jiffies`**
  - **역할:** 게임 시작 시점과 정답 시점의 `jiffies`. 차이를 `HZ`로 나눠 걸린 시간(초)을 구함
  - **크기:** 8B (`unsigned long`)

### `Device_distance.c`

- **`measure_timer`**
  - **역할:** 0.1초마다 측정을 요청하는 커널 타이머. `DEFINE_TIMER()`로 선언

- **`my_workqueue` / `measure_work`**
  - **역할:** local workqueue(`my_dist_wq`)와 측정용 work item. work item은 `DECLARE_WORK()`로 선언

- **`dist_lock`**
  - **역할:** `my_flag`, `isr_count`, `dist_us`, `dist_latest_us`를 보호하는 스핀락

- **`my_flag`**
  - **역할:** echo 측정 완료 플래그 (ISR → work 핸들러)
  - **값:** `0` (측정 중), `1` (완료)

- **`isr_count`**
  - **역할:** 한 번의 측정에서 들어온 인터럽트 횟수. 홀수는 rising edge, 짝수는 falling edge

- **`dist_us`**
  - **역할:** 측정 중인 echo 폭(us)

- **`dist_latest_us`**
  - **역할:** 가장 최근에 측정이 끝난 echo 폭(us). ioctl이 읽는 값
  - **값:** 측정값 / 측정 실패 시 `-1`

### `Device_buzzer.c`

- **`buzzer_pwm`**
  - **역할:** 디바이스 트리에서 받은 PWM 장치 (`struct pwm_device *`)

---

## 5. 함수 설정

### `App_MainGame.c`

#### `play_song(int fd, const struct note *song, int count)`

- 음마다 부저 On → `usleep(ms)` → Off → 30ms 쉼을 반복

#### `calc_score(double sec, int pushes)`

- `100 − (int)(sec / 30 × 50) − (pushes − 1) × 10`, 결과가 10보다 작으면 10

#### `main()`

- **초기화**
  - `/dev/myled1`, `/dev/myswitch1` 열기

- **메인 루프 (`for (;;)` 동작)**
  1. **Start 대기 단계 (`start_flag == 0`)**
     - `MY_IOCTL_CMD_WAIT_LED` : 전체 LED 켬
     - Start IRQ 켜기, Measure IRQ 끄기
     - 스레드 `thread_wait_start_switch()`가 `MY_IOCTL_CMD_START_SWITCH`로 대기, 메인은 `pthread_join()`
     - Start IRQ 끄기, `MY_IOCTL_CMD_START_LED` : 5번 점멸
     - `start_flag = 1`
  2. **게임 단계 (`start_flag == 1`)**
     - `fork()`로 Play 프로세스 생성
     - 메인은 `waitpid(play_pid)`로 Play 프로세스 종료를 기다린 뒤 `start_flag = 0`

- **Play 프로세스**
  1. `/dev/myled2`, `/dev/myswitch2`(논블로킹), `/dev/mydistance`, `/dev/mybuzzer` 열기
  2. 음별 거리 구간을 터미널에 출력
  3. 임의의 음 선택 후 부저 On → `sleep(2)` → Off, 문제 음 이름 출력
  4. Measure IRQ 켜기, `MY_IOCTL_CMD_SET_START_TIME`으로 시작 시각 기록
  5. `fork()`로 LED Timer 프로세스 생성
  6. 10ms마다 Measure 스위치 확인
     - 눌렸으면 `push_count`를 올리고 `MY_IOCTL_CMD_GET_DIST_MAIN`으로 거리를 읽어 `us / 58.0`으로 cm 변환
     - 구간 안 : `success = 1`, `MY_IOCTL_CMD_SET_END_TIME`, `kill(led_timer_pid, SIGKILL)`, `waitpid()` 후 루프 탈출
     - 구간 밖 : 측정 거리 출력, 빨간색 LED 켬, 그 거리에 해당하는 음을 0.25초 재생
     - `waitpid(..., WNOHANG)`로 LED Timer 프로세스 종료(시간 초과) 확인
  7. 결과 표시
     - 성공 : `MY_IOCTL_CMD_GET_TAKE_TIME`으로 걸린 시간을 읽어 점수 출력 → 빨간색 LED 끔, 초록색·노란색 LED 켬 → `play_song(song_success)` → `sleep(2)` → 끔
     - 시간 초과 : 0점 출력 → 노란색·빨간색 LED 켬 → `play_song(song_timeout)` → `sleep(2)` → 끔
  8. 장치 파일 4개를 닫고 종료

- **LED Timer 프로세스**
  - `/dev/myled3`을 열고 `MY_IOCTL_CMD_TIMER_START` 호출 (30초 동안 블록)
  - ioctl이 리턴하면 `exit(EXIT_SUCCESS)`

### `App_logDistance.c`

#### `main()`

- `/dev/mydistance`를 열고 `dist.log`를 이어 쓰기(`"a"`)로 엶
- 0.1초마다 `MY_IOCTL_CMD_GET_DIST_LOG`로 값을 읽어 `us, cm` 한 줄을 기록 (측정 실패는 `no echo`)
- 줄마다 `fflush()`를 해서 `tail -f`로 바로 볼 수 있게 함

### `Device_led.c`

- **`led_init(void)`**
  - LED 3개 핀을 출력으로 설정 (`SYS_RIO`, FUNCSEL 5)

- **`led_{green,red,yellow}_{on,off}(void)`, `led_all_{on,off}(void)`**
  - `RIO_SET_OUT` / `RIO_CLR_OUT`에 해당 비트 기록

- **`led_timer_handler(struct timer_list *timer)`**
  - 경과 시간이 30초 이상이면 노란색 LED를 끄고 `led_timer_done = 1`, `wake_up_interruptible()`
  - 아니면 노란색 LED를 뒤집고, 경과 시간에 따라 2초 / 1초 / 0.5초 뒤로 `mod_timer()`

- **`device_ioctl()`**
  - 부 번호 0 : 전체 켜기, 5번 점멸
  - 부 번호 1 : LED 개별 On / Off
  - 부 번호 2 : 타이머 시작 후 `wait_event_interruptible()`로 대기, 깨어나면 `timer_delete_sync()`와 LED 끄기

- **`driver_probe()` / `driver_remove()`**
  - probe : 문자 디바이스 등록, 레지스터 `ioremap`, `led_init()` (타이머는 `DEFINE_TIMER()`로 선언되어 따로 준비하지 않음)
  - remove : 타이머 정지 후 `iounmap`, 문자 디바이스 해제

### `Device_switch.c`

- **`key_interrupt_init(void)`**
  - 스위치 2개 핀의 입력 활성화, 내부 풀업 / 풀다운 해제

- **`key_start_isr()` / `key_measure_isr()`**
  - 각각 `my_start_flag`, `my_measure_flag`를 1로 설정. Start 쪽은 대기 큐를 깨움

- **`device_ioctl()`**
  - 공통 : IRQ 켜기 / 끄기 명령 4개를 먼저 처리하고 리턴
  - 부 번호 3 : 플래그를 지운 뒤 Start 스위치 대기
  - 부 번호 4 : Measure 플래그 확인 후 1 또는 `-EAGAIN`, 시작·종료 시각 기록, 걸린 시간(초) 반환

- **`device_open()`**
  - 부 번호 4를 열 때 `my_measure_flag`를 지움

### `Device_distance.c`

- **`hcsr04_init(void)` / `hcsr04_interrupt_init(void)`**
  - TRIG 핀 출력 설정, ECHO 핀 입력 설정

- **`measure_timer_handler(struct timer_list *timer)`**
  - `queue_work()`로 측정 요청 후 0.1초 뒤로 `mod_timer()`

- **`measure_work_handler(struct work_struct *work)`**
  - `my_flag`, `isr_count` 초기화 → TRIG 10us 펄스 → `wait_event_timeout()` 최대 80ms
  - 성공 시 `dist_latest_us = dist_us`, 시간 초과 시 `dist_latest_us = -1`

- **`hcsr04_isr()`**
  - 홀수 번째(rising) : 시작 시각 기록
  - 짝수 번째(falling) : 시각 차를 `dist_us`에 저장, `my_flag = 1`, `wake_up()`

- **`device_ioctl()`**
  - `MY_IOCTL_CMD_GET_DIST_MAIN` : 스핀락을 잡고 `dist_latest_us`를 읽어 사용자 영역으로 복사
  - `MY_IOCTL_CMD_GET_DIST_LOG` : 락 없이 `dist_latest_us`를 읽어 사용자 영역으로 복사

- **`driver_probe()` / `driver_remove()`**
  - probe : 스핀락 → workqueue → `request_irq()` → 타이머 시작 (work item과 타이머는 정적으로 선언)
  - remove : 타이머 정지 → work 종료 대기 → workqueue 제거 → IRQ 해제

### `Device_buzzer.c`

- **`buzzer_on(int freq)`**
  - 주기 = `NSEC_PER_SEC / freq`, 듀티 50%로 PWM 출력

- **`buzzer_off(void)`**
  - PWM 출력 끔

- **`driver_probe()` / `driver_remove()`**
  - probe : `pwm_get()`으로 PWM 장치 획득
  - remove : 부저 끄고 `pwm_put()`

---

## 6. Timer 설정

| 타이머 | 위치 | 주기 | 역할 |
|---|---|---|---|
| `measure_timer` | `Device_distance.c` | 0.1초 (`HZ / 10`) | 거리 측정 work 요청, 스스로 다시 예약 |
| `led_timer` | `Device_led.c` | 2초 → 1초 → 0.5초 | 노란색 LED 점멸, 30초 뒤 종료 |

- **`define`**
  - `MEASURE_PERIOD` : `HZ / 10`
  - `ECHO_TIMEOUT_MS` : `80`
  - `LED_TIMER_LIMIT` : `30 * HZ`

- 두 타이머 모두 `DEFINE_TIMER()`로 선언하고, `expires` 대입 + `add_timer()`로 시작하며, 핸들러 안의 `mod_timer()`로 갱신합니다.

---

## 7. Interrupt 설정

| 핸들러 | 위치 | 핀 | 트리거 | 동작 |
|---|---|---|---|---|
| `key_start_isr()` | `Device_switch.c` | GPIO26 | Falling Edge | `my_start_flag = 1`, 대기 중인 ioctl을 깨움 |
| `key_measure_isr()` | `Device_switch.c` | GPIO19 | Falling Edge | `my_measure_flag = 1` |
| `hcsr04_isr()` | `Device_distance.c` | GPIO22 | Rising + Falling Edge | echo 폭 계산, work 핸들러를 깨움 |

- IRQ 번호는 디바이스 트리 오버레이의 `interrupts` 속성에서 `platform_get_irq()`로 받습니다.

---

## 8. 개발 환경

<!-- 수정: 실제 환경에 맞게 확인한다. -->

| 항목 | 값 |
|---|---|
| 보드 | Raspberry Pi 5 (BCM2712 + RP1) |
| 커널 | TODO: `uname -r` 결과 (6.6 계열) |
| 컴파일러 | `aarch64-linux-gnu-gcc` |
| GPIO 제어 | RP1 레지스터 직접 접근 (`IO_BANK0`, `SYS_RIO0`, `PADS_BANK0`) |
