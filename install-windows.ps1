param([switch]$Autostart)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$arguments = @('-3', 'install.py')
if ($Autostart) { $arguments += '--autostart' }
& py @arguments
if ($LASTEXITCODE -ne 0) { throw 'Falha na instalação. Verifique se o Python 3.11+ está instalado.' }
