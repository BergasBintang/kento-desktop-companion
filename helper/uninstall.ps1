# Removes the popup helper. Run from an administrator PowerShell.
#Requires -RunAsAdministrator
$name = 'Kento Popup Helper'
Stop-ScheduledTask -TaskName $name -ErrorAction SilentlyContinue
Unregister-ScheduledTask -TaskName $name -Confirm:$false -ErrorAction SilentlyContinue
Get-Process KentoHelper -ErrorAction SilentlyContinue | ForEach-Object { $_.Kill(); $_.WaitForExit() }
Remove-Item (Join-Path $env:ProgramFiles 'Kento\KentoHelper.exe') -ErrorAction SilentlyContinue
Remove-Item (Join-Path $env:ProgramFiles 'Kento') -ErrorAction SilentlyContinue
"Removed."
