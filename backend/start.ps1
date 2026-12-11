$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $scriptDir

$pythonLauncher = Get-Command py -ErrorAction SilentlyContinue
if ($pythonLauncher)
{
    & $pythonLauncher.Source .\server.py
}
else
{
    $pythonCommand = Get-Command python -ErrorAction Stop
    & $pythonCommand.Source .\server.py
}

if ($LASTEXITCODE -ne 0)
{
    exit $LASTEXITCODE
}
