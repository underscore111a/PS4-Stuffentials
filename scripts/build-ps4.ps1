$ErrorActionPreference = "Stop"

$Toolchain = "C:\ps4sdk\OpenOrbis\PS4Toolchain"
$env:OO_PS4_TOOLCHAIN = $Toolchain
$env:DOTNET_ROLL_FORWARD = "Major"
$LlvmBin   = "C:\llvm\bin"
$ClangXX   = Join-Path $LlvmBin "clang++.exe"
$LdLld     = Join-Path $LlvmBin "ld.lld.exe"
$WinTools  = Join-Path $Toolchain "bin\windows"

$Title     = "PS4 Stuffentials"
$Version   = "1.00"
$TitleId   = "STUF00001"
$ContentId = "IV0000-STUF00001_00-STUFFENTIALS0000"

$ObjDir = "build\obj-ps4"
New-Item -ItemType Directory -Force -Path $ObjDir | Out-Null
New-Item -ItemType Directory -Force -Path "build" | Out-Null

$Sources = @(
  "app\main.cpp",
  "app\app.cpp",
  "app\app_screens.cpp",
  "app\core\util.cpp",
  "app\core\json.cpp",
  "app\core\sha256.cpp",
  "app\core\version.cpp",
  "app\core\log.cpp",
  "app\core\settings.cpp",
  "app\core\http.cpp",
  "app\gfx\canvas.cpp",
  "app\gfx\font.cpp",
  "app\gfx\icons.cpp",
  "app\gfx\image.cpp",
  "app\ui\ui.cpp",
  "app\ui\keyboard.cpp",
  "app\modules\media.cpp",
  "app\modules\browser.cpp",
  "app\modules\files.cpp",
  "app\modules\downloads.cpp",
  "app\modules\updates.cpp",
  "app\platform\platform_sdl.cpp",
  "app\platform\platform_http_ps4.cpp"
)

$CxxFlags = @(
  "--target=x86_64-pc-freebsd12-elf",
  "-fPIC",
  "-funwind-tables",
  "-std=c++17",
  "-O2",
  "-DSTF_PS4",
  "-D_POSIX_C_SOURCE=200809L",
  "-D_BSD_SOURCE",
  "-Wall",
  "-Wextra",
  "-Wno-unused-parameter",
  "-isystem", "$Toolchain\include\c++\v1",
  "-isystem", "$Toolchain\include",
  "-isystem", "$Toolchain\include\SDL2",
  "-Iapp",
  "-Ithird_party",
  "-Ithird_party\stb",
  "-Ithird_party\miniaudio"
)

$Objs = @()
foreach ($src in $Sources) {
  $flat = ($src -replace '[\\/]', '_') -replace '\.cpp$', '.o'
  $obj = Join-Path $ObjDir $flat
  $Objs += $obj
  $need = (-not (Test-Path $obj)) -or ((Get-Item $src).LastWriteTime -gt (Get-Item $obj).LastWriteTime)
  if ($need) {
    Write-Host "CC $src"
    & $ClangXX @CxxFlags -c $src -o $obj
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $src" }
  }
}

$Elf  = "build\stuffentials.elf"
$Oelf = "build\stuffentials.oelf"
$Libs = @(
  "-lc", "-lkernel", "-lc++",
  "-lSceUserService", "-lSceVideoOut", "-lSceAudioOut", "-lScePad",
  "-lSceSysmodule", "-lSceFreeType", "-lSDL2",
  "-lSceRtc", "-lSceNet", "-lSceNetCtl", "-lSceHttp", "-lSceSsl",
  "-lSceAppInstUtil", "-lSceSystemService", "-lSceLncUtil"
)

Write-Host "LD $Elf"
& $LdLld -m elf_x86_64 -pie --script "$Toolchain\link.x" --eh-frame-hdr `
  "-L$Toolchain\lib" @Libs "$Toolchain\lib\crt1.o" @Objs -o $Elf
if ($LASTEXITCODE -ne 0) { throw "Link failed" }

Write-Host "FSELF eboot.bin"
& "$WinTools\create-fself.exe" -in="$Elf" -out="$Oelf" --eboot "eboot.bin" --paid 0x3800000000000011
if ($LASTEXITCODE -ne 0) { throw "create-fself failed" }

Write-Host "SFO sce_sys/param.sfo"
$PkgTool = "$WinTools\PkgTool.Core.exe"
& $PkgTool sfo_new "sce_sys/param.sfo"
& $PkgTool sfo_setentry "sce_sys/param.sfo" APP_TYPE --type Integer --maxsize 4 --value 1
& $PkgTool sfo_setentry "sce_sys/param.sfo" APP_VER --type Utf8 --maxsize 8 --value $Version
& $PkgTool sfo_setentry "sce_sys/param.sfo" ATTRIBUTE --type Integer --maxsize 4 --value 0
& $PkgTool sfo_setentry "sce_sys/param.sfo" CATEGORY --type Utf8 --maxsize 4 --value "gd"
& $PkgTool sfo_setentry "sce_sys/param.sfo" CONTENT_ID --type Utf8 --maxsize 48 --value $ContentId
& $PkgTool sfo_setentry "sce_sys/param.sfo" DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
& $PkgTool sfo_setentry "sce_sys/param.sfo" SYSTEM_VER --type Integer --maxsize 4 --value 0
& $PkgTool sfo_setentry "sce_sys/param.sfo" TITLE --type Utf8 --maxsize 128 --value $Title
& $PkgTool sfo_setentry "sce_sys/param.sfo" TITLE_ID --type Utf8 --maxsize 12 --value $TitleId
& $PkgTool sfo_setentry "sce_sys/param.sfo" VERSION --type Utf8 --maxsize 8 --value $Version

$PkgFiles = @(
  "eboot.bin",
  "sce_sys/about/right.sprx",
  "sce_sys/param.sfo",
  "sce_sys/icon0.png"
)
Get-ChildItem -File "sce_module" | ForEach-Object { $PkgFiles += "sce_module/$($_.Name)" }
Get-ChildItem -File -Recurse "assets" | ForEach-Object {
  $rel = $_.FullName.Substring((Get-Location).Path.Length + 1) -replace '\\', '/'
  $PkgFiles += $rel
}

$FileList = $PkgFiles -join " "
Write-Host "GP4 pkg.gp4 ($($PkgFiles.Count) files)"
& "$WinTools\create-gp4.exe" -out "pkg.gp4" --content-id=$ContentId --files "$FileList"
if ($LASTEXITCODE -ne 0) { throw "create-gp4 failed" }

# create-gp4 only emits standard sample subdirs under assets/; ensure assets/music is declared.
$gp4Text = Get-Content "pkg.gp4" -Raw
if ($gp4Text -notmatch '<dir targ_name="music"') {
  $gp4Text = $gp4Text -replace '<dir targ_name="assets">', "<dir targ_name=`"assets`">`r`n`t`t`t<dir targ_name=`"music`" />"
  Set-Content "pkg.gp4" $gp4Text -NoNewline
}

Write-Host "PKG build/$ContentId.pkg"
& $PkgTool pkg_build "pkg.gp4" "build"
if ($LASTEXITCODE -ne 0) { throw "pkg_build failed" }

$PkgPath = "build\$ContentId.pkg"
$AliasPath = "build\PS4-Stuffentials.pkg"
Copy-Item $PkgPath $AliasPath -Force
Write-Host "SUCCESS: $PkgPath and $AliasPath"
Get-Item $PkgPath, $AliasPath | Select-Object Name, Length
