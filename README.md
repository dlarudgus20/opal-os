# opal-os

`opal-os`는 `pc-x64` 타깃의 학습용 운영체제 프로젝트입니다.

## 개발 흐름
- 서브프로젝트 빌드 (kernel, start 등)
- ISO 생성 + QEMU 부팅
- 커널 테스트(`make test`)

## 요구 도구
- `make` / `make build`
  - `make`, `nasm`
  - `x86_64-elf-*` 툴체인 (`gcc`, `objcopy`, `objdump`, `gcc-ar`, `gcc-nm`)
  - `python3` (`tools/` 스크립트 실행용)
- `make iso`
  - `grub-mkrescue`, `xorriso`, `mtools`
    - `grub-pc` for BIOS
    - `grub-efi-amd64` for UEFI
- `make run` / `make test`
  - `qemu-system-x86_64`
- `make disk-images`
  - `qemu-img` (`qemu-utils`)

## 빠른 시작
### 1) 빌드
```bash
make
```

커널(`kernel.sys`)을 빌드합니다. `make -C kernel build`와 동일합니다.

### 2) ISO 생성
```bash
make iso
```

커널과 유저모드 프로그램을 포함하여 필요한 바이너리를 모두 빌드하고 부팅 iso를 만듭니다.

### 3) 실행
```bash
make run
# UEFI 펌웨어로 실행
make run UEFI=1
# 테스트 실행
make test
make test UEFI=1
```

### 4) 디스크 이미지 생성(선택)
```bash
make disk-images
```

생성된 `hda.img`, `hdb.img`, `hdd.img`는 `make run` 시 자동 연결됩니다.

## make 주요 변수
- `CONFIG=debug|release`
- `PLATFORM=pc-x64`

예시:
```bash
make CONFIG=release
make -C kernel build CONFIG=debug PLATFORM=pc-x64
```

## 정리
```bash
make clean      # 현재 구성 빌드 결과물 정리
make clean-test # 현재 구성의 테스트 빌드 결과물 정리
make fullclean  # 모든 빌드 결과물 정리
```

## 문서
더 자세한 정보는 [`docs/`](docs/) 폴더 및 서브프로젝트 `README.md`를 참고하세요.
