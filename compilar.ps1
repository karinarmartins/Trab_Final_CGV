# Compila o jogo no Windows com o g++ do MSYS2 (ucrt64) e gera bin\Debug\main.exe.
#
# Uso (no PowerShell, na pasta do projeto):
#   .\compilar.ps1           compila só o que mudou
#   .\compilar.ps1 -Rodar    compila e abre o jogo
#   .\compilar.ps1 -Tudo     recompila todos os arquivos
#
# Os arquivos intermediários (.o) ficam em build\obj. Um .cpp é recompilado
# quando ele mudou ou quando algum arquivo de include\ mudou depois da
# última compilação dele.

param(
    [switch]$Rodar,
    [switch]$Tudo
)

$ErrorActionPreference = "Stop"
$Projeto = $PSScriptRoot
Set-Location $Projeto

# Compilador: o g++ do MSYS2 precisa das DLLs da pasta dele, então ela vai
# na frente do PATH (sem isso o compilador pode falhar sem mostrar erro)
$Msys = "C:\msys64\ucrt64\bin"
if (-not (Test-Path "$Msys\g++.exe")) {
    Write-Host "ERRO: nao encontrei $Msys\g++.exe (instale o MSYS2 com o pacote mingw-w64-ucrt-x86_64-gcc)." -ForegroundColor Red
    exit 1
}
$env:PATH = "$Msys;" + $env:PATH

# O Windows não deixa substituir o main.exe com o jogo aberto
$Exe = Join-Path $Projeto "bin\Debug\main.exe"
$Aberto = Get-Process main -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $Exe }
if ($Aberto) {
    Write-Host "O jogo esta aberto. Feche a janela do jogo e rode de novo." -ForegroundColor Yellow
    exit 1
}

# Mesma lista de arquivos do CMakeLists.txt
$Fontes = @(
    "src/main.cpp", "src/recursos.cpp", "src/cena.cpp", "src/camera.cpp", "src/collisions.cpp",
    "src/decoracao.cpp", "src/menu.cpp", "src/necessidades.cpp", "src/ui.cpp",
    "src/personagem.cpp", "src/corrida.cpp", "src/corrida_desenho.cpp", "src/ambiente.cpp", "src/cenario.cpp", "src/loja.cpp", "src/missoes.cpp", "src/sombras.cpp", "src/salvamento.cpp", "src/particulas.cpp", "src/bloom.cpp",
    "src/esqueleto.cpp", "src/correcao.cpp", "src/textrendering.cpp",
    "src/tiny_obj_loader.cpp", "src/stb_image.cpp", "src/glad.c"
)

$Obj = Join-Path $Projeto "build\obj"
New-Item -ItemType Directory -Force $Obj | Out-Null
New-Item -ItemType Directory -Force (Join-Path $Projeto "bin\Debug") | Out-Null

# Data do include mais recente (bibliotecas grandes não mudam e ficam de fora)
$UltimoInclude = (Get-ChildItem include -Recurse -File -Include *.h, *.hpp |
    Where-Object { $_.FullName -notmatch "\\(glm|GLFW|KHR|glad)\\" -and
                   $_.Name -notin @("stb_image.h", "tiny_obj_loader.h", "dejavufont.h") } |
    Measure-Object -Property LastWriteTime -Maximum).Maximum

# Quais arquivos precisam ser compilados
$Compilar = @()
foreach ($f in $Fontes) {
    $nome = [IO.Path]::GetFileNameWithoutExtension($f)
    $o = Join-Path $Obj "$nome.o"
    $precisa = $Tudo -or -not (Test-Path $o)
    if (-not $precisa) {
        $data_o = (Get-Item $o).LastWriteTime
        $precisa = (Get-Item $f).LastWriteTime -gt $data_o -or
                   ($f -notmatch "glad|stb_image|tiny_obj_loader" -and $UltimoInclude -gt $data_o)
    }
    if ($precisa) { $Compilar += $f }
}

$Inicio = Get-Date
if ($Compilar.Count -eq 0) {
    Write-Host "Nada mudou desde a ultima compilacao."
} else {
    Write-Host "Compilando $($Compilar.Count) arquivo(s)..."
    # Um processo do compilador por arquivo, todos ao mesmo tempo
    $Processos = foreach ($f in $Compilar) {
        $nome = [IO.Path]::GetFileNameWithoutExtension($f)
        if ($f.EndsWith(".c")) { $compilador = "gcc"; $padrao = "" }
        else                   { $compilador = "g++"; $padrao = "-std=c++11" }
        $argumentos = "$padrao -g -Iinclude -c $f -o `"$Obj\$nome.o`""
        Remove-Item "$Obj\$nome.o", "$Obj\$nome.log" -ErrorAction SilentlyContinue
        $p = Start-Process $compilador -ArgumentList $argumentos -NoNewWindow -PassThru `
                           -RedirectStandardError "$Obj\$nome.log"
        [PSCustomObject]@{ Arquivo = $f; Nome = $nome; Processo = $p }
    }
    $Processos | ForEach-Object { $_.Processo.WaitForExit() }

    $Falhou = $false
    foreach ($c in $Processos) {
        $log = Get-Content "$Obj\$($c.Nome).log" -ErrorAction SilentlyContinue
        if (-not (Test-Path "$Obj\$($c.Nome).o")) {
            Write-Host "`nERRO ao compilar $($c.Arquivo):" -ForegroundColor Red
            $log | Select-Object -First 30 | ForEach-Object { Write-Host $_ }
            $Falhou = $true
        } elseif ($log) {
            Write-Host "`nAvisos em $($c.Arquivo):" -ForegroundColor Yellow
            $log | Select-Object -First 15 | ForEach-Object { Write-Host $_ }
        }
    }
    if ($Falhou) { exit 1 }
}

# Liga tudo em um executável (runtime do C++ estática: o main.exe não
# depende das DLLs do MSYS2)
$Objetos = $Fontes | ForEach-Object { Join-Path $Obj ([IO.Path]::GetFileNameWithoutExtension($_) + ".o") }
& g++ -static @Objetos lib-ucrt-64/libglfw3.a -lgdi32 -lopengl32 -o bin/Debug/main.exe
if ($LASTEXITCODE -ne 0) {
    Write-Host "ERRO ao gerar o main.exe." -ForegroundColor Red
    exit 1
}
$Segundos = [int]((Get-Date) - $Inicio).TotalSeconds
Write-Host "Pronto: bin\Debug\main.exe ($Segundos s)" -ForegroundColor Green

# O jogo procura os arquivos em ..\..\data, então roda de dentro de bin\Debug
if ($Rodar) {
    Start-Process -FilePath $Exe -WorkingDirectory (Join-Path $Projeto "bin\Debug")
}
