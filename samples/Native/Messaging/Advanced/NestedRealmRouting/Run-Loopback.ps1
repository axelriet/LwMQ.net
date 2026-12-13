<#
.SYNOPSIS
    Runs the NestedRealmRouting sample on one Windows instance.

.DESCRIPTION
    The script starts five locator hosts that stand for container A, VM A, the
    Hyper-V host, VM B, and container B. It starts the service, the two VM
    routers, an LmqSwitch instance between the routers, and then the client.

        client --npipe--> router A --host link--> LmqSwitch --host link--> router B --npipe--> service

    The two host links use Hyper-V socket loopback by default, which needs the
    Hyper-V socket provider of Windows. Use -HostLink npipe on a Windows
    instance without it. Each locator host uses lwmq-locator-scenariohost.exe
    from the SDK tools directory: the production lwmq-locator.exe serves one
    Windows realm, and this run needs five separate directories.

    The script uses ordinary user access. It writes its key file, state files,
    and process output in a new directory under the temporary directory and
    stops every process that it started.

.EXAMPLE
    .\Run-Loopback.ps1

.EXAMPLE
    .\Run-Loopback.ps1 -HostLink npipe -Count 10
#>
[CmdletBinding()]
param(
    [string] $Sample = (Join-Path $PSScriptRoot '..\..\..\..\bin\NestedRealmRouting\x64\Release\NestedRealmRouting.exe'),
    [string] $LocatorHost = (Join-Path $env:ProgramFiles 'LwMQ.SDK\tools\lwmq-locator-scenariohost.exe'),
    [string] $Switch = (Join-Path $env:SystemRoot 'System32\LwMQ\lwmq-switch.exe'),
    [string] $RuntimeDirectory,
    [ValidateSet('hvsocket', 'npipe')]
    [string] $HostLink = 'hvsocket',
    [ValidateRange(1, 1000)]
    [int] $Count = 5
)

$ErrorActionPreference = 'Stop'

foreach ($path in @($Sample, $LocatorHost, $Switch))
{
    if (-not (Test-Path -LiteralPath $path -PathType Leaf))
    {
        throw "Not found: $path. Build the sample in Release and install the LwMQ runtime and SDK, or pass -Sample, -LocatorHost, and -Switch."
    }
}

if ($RuntimeDirectory)
{
    $env:PATH = "$RuntimeDirectory;$env:PATH"
}

$id = [Guid]::NewGuid().ToString('N').Substring(0, 8)
$work = Join-Path ([IO.Path]::GetTempPath()) "LwMQ.NestedRealmRouting.$id"
New-Item -ItemType Directory -Path $work | Out-Null

# Every member of the mesh uses the same 32-byte key.
$key = [byte[]]::new(32)
[Security.Cryptography.RandomNumberGenerator]::Fill($key)
[IO.File]::WriteAllBytes("$work\mesh.key", $key)

# Fixed node GUIDs let each router name the node at the far end of its link.
$node = @{
    ContainerA = '11111111-aaaa-4000-8000-000000000001'
    VmA        = '22222222-aaaa-4000-8000-000000000002'
    Host       = '33333333-aaaa-4000-8000-000000000003'
    VmB        = '44444444-aaaa-4000-8000-000000000004'
    ContainerB = '55555555-aaaa-4000-8000-000000000005'
}

if ($HostLink -eq 'hvsocket')
{
    # Hyper-V socket loopback needs no service registration.
    $directoryA = 'hvsocket://loopback:21057'
    $directoryB = 'hvsocket://loopback:21058'
    $dataA = 'hvsocket://loopback:21059'
    $dataB = 'hvsocket://loopback:21060'
}
else
{
    $directoryA = "npipe://nested-$id-host-directory-a"
    $directoryB = "npipe://nested-$id-host-directory-b"
    $dataA = "npipe://nested-$id-host-data-a"
    $dataB = "npipe://nested-$id-host-data-b"
}

$containerDirectoryA = "npipe://nested-$id-container-directory-a"
$containerDirectoryB = "npipe://nested-$id-container-directory-b"
$containerDataA = "npipe://nested-$id-container-data-a"
$containerDataB = "npipe://nested-$id-container-data-b"

$processes = [Collections.Generic.List[Diagnostics.Process]]::new()

function Start-Role
{
    param([string] $Name, [string] $Path, [string] $Arguments)

    $process = Start-Process -FilePath $Path -ArgumentList $Arguments -PassThru -WindowStyle Hidden `
        -RedirectStandardOutput "$work\$Name.out" -RedirectStandardError "$work\$Name.err"

    $processes.Add($process)

    return $process
}

function Start-Locator
{
    param([string] $Name, [string] $Links)

    $arguments = "-endpoint Nested.$id.$Name -node $($node[$Name]) -state `"$work\$Name.state`" -keyfile `"$work\mesh.key`" $Links"

    $null = Start-Role "locator-$Name" $LocatorHost $arguments
}

try
{
    # The directory mesh: container A - VM A - host - VM B - container B.
    Start-Locator 'VmA' "-listen $containerDirectoryA -listen $directoryA"
    Start-Locator 'VmB' "-listen $containerDirectoryB -listen $directoryB"
    Start-Locator 'Host' "-peer $directoryA -peer $directoryB"
    Start-Locator 'ContainerA' "-peer $containerDirectoryA"
    Start-Locator 'ContainerB' "-peer $containerDirectoryB"
    Start-Sleep -Seconds 3

    # The data path. Each VM router listens on the pipe of its container and on
    # its host link, as a VM does for a mapped pipe and a Hyper-V socket.
    $routerB = Start-Role 'router-b' $Sample "router -locator Nested.$id.VmB -ingress $dataB -listen -egress $containerDataB -next $($node.ContainerB) -count $Count"
    $routerA = Start-Role 'router-a' $Sample "router -locator Nested.$id.VmA -ingress $containerDataA -listen -egress $dataA -next $($node.VmB) -count $Count"
    $service = Start-Role 'service' $Sample "service -locator Nested.$id.ContainerB -connect -ingress $containerDataB -count $Count"
    $null = Start-Role 'switch' $Switch "-connect -in $dataA -out $dataB -buffer-size 4096 -buffer-count 8"
    Start-Sleep -Seconds 2

    & $Sample client -locator "Nested.$id.ContainerA" -egress $containerDataA -next $node.VmA -count $Count
    $clientExit = $LASTEXITCODE

    foreach ($process in @($service, $routerB, $routerA))
    {
        $null = $process.WaitForExit(30000)
    }

    foreach ($name in @('router-a', 'router-b', 'service'))
    {
        Write-Host "---- $name"
        Get-Content "$work\$name.out", "$work\$name.err" | Where-Object { $_ } | ForEach-Object { Write-Host "  $_" }
    }

    $failed = ($clientExit -ne 0) -or (@($service, $routerA, $routerB) | Where-Object { (-not $_.HasExited) -or ($_.ExitCode -ne 0) })

    if ($failed)
    {
        Write-Host "The loopback run failed. Process output is in $work"

        exit 1
    }

    Write-Host "The service received $Count routed buffers through both routers and the switch."
}
finally
{
    $processes | Where-Object { -not $_.HasExited } | ForEach-Object { Stop-Process -Id $_.Id -Force }
}
