# Installs the popup helper and starts it at every sign-in. Run from an administrator PowerShell.
#Requires -RunAsAdministrator
$ErrorActionPreference = 'Stop'
$name = 'Kento Popup Helper'
$folder = Join-Path $env:ProgramFiles 'Kento'   # only administrators can change files here
$exe = Join-Path $folder 'KentoHelper.exe'

Stop-ScheduledTask -TaskName $name -ErrorAction SilentlyContinue
Get-Process KentoHelper -ErrorAction SilentlyContinue | ForEach-Object { $_.Kill(); $_.WaitForExit() }
New-Item -ItemType Directory -Force $folder | Out-Null
Copy-Item (Join-Path $PSScriptRoot '..\bin\KentoHelper.exe') $exe -Force
# Windows may leave whoever created a folder able to change it. Hand it to the Administrators group,
# so that an ordinary program cannot swap the helper for something that would then run as administrator.
icacls $folder /setowner '*S-1-5-32-544' /T /Q | Out-Null
if ($LASTEXITCODE) { throw 'Could not protect the helper folder' }
icacls $folder /reset /T /Q | Out-Null
if ($LASTEXITCODE) { throw 'Could not protect the helper folder' }

$user = [Security.Principal.WindowsIdentity]::GetCurrent().Name
Register-ScheduledTask -TaskName $name -Force `
    -Action (New-ScheduledTaskAction -Execute $exe) `
    -Trigger (New-ScheduledTaskTrigger -AtLogOn -User $user) `
    -Principal (New-ScheduledTaskPrincipal -UserId $user -LogonType Interactive -RunLevel Highest) `
    -Settings (New-ScheduledTaskSettingsSet -AllowStartIfOnBatteries -DontStopIfGoingOnBatteries -ExecutionTimeLimit 0) | Out-Null
Start-ScheduledTask -TaskName $name
"Installed $exe and the task '$name' for $user."
