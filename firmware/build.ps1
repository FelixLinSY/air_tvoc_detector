$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent $MyInvocation.MyCommand.Path
$BuildDir = Join-Path $Root "build"
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null

$Toolchain = "C:\Program Files (x86)\Arm GNU Toolchain arm-none-eabi\14.3 rel1\bin"
$CC      = Join-Path $Toolchain "arm-none-eabi-gcc.exe"
$OBJCOPY = Join-Path $Toolchain "arm-none-eabi-objcopy.exe"
$SIZE    = Join-Path $Toolchain "arm-none-eabi-size.exe"

$Sources = @(
    (Join-Path $Root "startup.c"),
    (Join-Path $Root "main.c"),
    (Join-Path $Root "mhz19b.c"),
    (Join-Path $Root "buzzer.c"),
    (Join-Path $Root "sensors.c"),
    (Join-Path $Root "lcd_anim.c"),
    (Join-Path (Split-Path -Parent $Root) "lcd_driver\mt05_lcd.c")
)

$CFlags = @(
    "-mcpu=cortex-m0plus", "-mthumb",
    "-Os", "-std=c99",
    "-Wall", "-Wextra", "-Werror",
    "-ffunction-sections", "-fdata-sections",
    "-I$Root",
    "-I$(Join-Path (Split-Path -Parent $Root) 'lcd_driver')"
)

$Objs = @()
foreach ($s in $Sources) {
    $name = [System.IO.Path]::GetFileNameWithoutExtension($s)
    $obj  = Join-Path $BuildDir "$name.o"
    & $CC @CFlags -c $s -o $obj
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    $Objs += $obj
}

$Elf = Join-Path $BuildDir "mt05_mhz19b.elf"
$Bin = Join-Path $BuildDir "mt05_mhz19b.bin"
$Hex = Join-Path $BuildDir "mt05_mhz19b.hex"
$Map = Join-Path $BuildDir "mt05_mhz19b.map"
$Ld  = Join-Path $Root "py32f002b.ld"

& $CC -mcpu=cortex-m0plus -mthumb -Os -nostartfiles "-specs=nano.specs" "-specs=nosys.specs" `
      "-Wl,--gc-sections,-Map=$Map" -T $Ld @Objs -lgcc -lc -o $Elf
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $OBJCOPY -O binary $Elf $Bin
& $OBJCOPY -O ihex   $Elf $Hex

Write-Output "=== BUILD SUCCEEDED ==="
& $SIZE $Elf
Write-Output "Binary: $Bin ($((Get-Item $Bin).Length) bytes)"
