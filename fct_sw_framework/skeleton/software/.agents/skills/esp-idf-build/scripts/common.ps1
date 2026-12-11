#Requires -Version 5.1

$Script:SkillScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path

function Resolve-ProjectRoot
{
    $currentPath = (Get-Location).Path
    if ((Test-Path (Join-Path $currentPath 'CMakeLists.txt')) -and (Test-Path (Join-Path $currentPath 'main')))
    {
        return $currentPath
    }

    $path = Resolve-Path (Join-Path $Script:SkillScriptDir '..\..\..\..')
    return $path.Path
}

function Test-EspIdfPath
{
    param(
        [AllowNull()]
        [string]$Path
    )

    if ([string]::IsNullOrWhiteSpace($Path))
    {
        return $false
    }

    return (Test-Path (Join-Path $Path 'export.ps1')) -and (Test-Path (Join-Path $Path 'tools\idf.py'))
}

function Convert-ToWindowsPath
{
    param(
        [AllowNull()]
        [string]$Path
    )

    if ([string]::IsNullOrWhiteSpace($Path))
    {
        return $null
    }

    return $Path -replace '/', '\'
}

function Get-JsonFile
{
    param(
        [string]$Path
    )

    if (-not (Test-Path $Path))
    {
        return $null
    }

    try
    {
        return Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
    }
    catch
    {
        Write-Warning "Unable to parse JSON file: $Path"
        return $null
    }
}

function Get-CMakeCacheValue
{
    param(
        [string]$CachePath,
        [string]$Name
    )

    if (-not (Test-Path $CachePath))
    {
        return $null
    }

    $escapedName = [regex]::Escape($Name)
    $line = Get-Content -LiteralPath $CachePath | Where-Object { $_ -match "^${escapedName}:[^=]*=(.*)$" } | Select-Object -First 1
    if ($null -eq $line)
    {
        return $null
    }

    return ($line -replace "^${escapedName}:[^=]*=", '')
}

function Get-CMakeCacheToolDirectories
{
    param(
        [string]$CachePath
    )

    if (-not (Test-Path $CachePath))
    {
        return @()
    }

    $directories = @()
    Get-Content -LiteralPath $CachePath | ForEach-Object {
        if ($_ -match '^[^#/][^=]*=([A-Za-z]:[/\\].*?\.exe)$')
        {
            $toolPath = Convert-ToWindowsPath $Matches[1]
            if (Test-Path $toolPath)
            {
                $directories += Split-Path -Parent $toolPath
            }
        }
    }

    return $directories | Select-Object -Unique
}

function Add-PathEntries
{
    param(
        [string[]]$Entries
    )

    $currentEntries = @()
    if (-not [string]::IsNullOrWhiteSpace($env:PATH))
    {
        $currentEntries = $env:PATH -split ';'
    }

    $newEntries = @()
    foreach ($entry in $Entries)
    {
        if ([string]::IsNullOrWhiteSpace($entry))
        {
            continue
        }

        $normalizedEntry = Convert-ToWindowsPath $entry
        if ((Test-Path $normalizedEntry) -and ($currentEntries -notcontains $normalizedEntry) -and ($newEntries -notcontains $normalizedEntry))
        {
            $newEntries += $normalizedEntry
        }
    }

    if ($newEntries.Count -gt 0)
    {
        $env:PATH = (($newEntries + $currentEntries) -join ';')
    }
}

function Resolve-EspIdfPath
{
    param(
        [string]$ProjectRoot
    )

    if (Test-EspIdfPath $env:IDF_PATH)
    {
        return (Convert-ToWindowsPath $env:IDF_PATH)
    }

    $projectDescription = Get-JsonFile (Join-Path $ProjectRoot 'build\project_description.json')
    if (($null -ne $projectDescription) -and (Test-EspIdfPath $projectDescription.idf_path))
    {
        return (Convert-ToWindowsPath $projectDescription.idf_path)
    }

    $configEnvironment = Get-JsonFile (Join-Path $ProjectRoot 'build\config.env')
    if (($null -ne $configEnvironment) -and (Test-EspIdfPath $configEnvironment.IDF_PATH))
    {
        return (Convert-ToWindowsPath $configEnvironment.IDF_PATH)
    }

    $componentKconfigs = $null
    if ($null -ne $configEnvironment)
    {
        $componentKconfigs = $configEnvironment.COMPONENT_KCONFIGS
    }

    if (-not [string]::IsNullOrWhiteSpace($componentKconfigs))
    {
        $firstKconfig = ($componentKconfigs -split ';' | Select-Object -First 1)
        $candidate = $firstKconfig -replace '/components/.*$', ''
        if (Test-EspIdfPath $candidate)
        {
            return (Convert-ToWindowsPath $candidate)
        }
    }

    return $null
}

function Resolve-EspIdfPythonPath
{
    param(
        [string]$ProjectRoot
    )

    if (-not [string]::IsNullOrWhiteSpace($env:IDF_PYTHON_ENV_PATH))
    {
        $candidate = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts\python.exe'
        if (Test-Path $candidate)
        {
            return $candidate
        }
    }

    $pythonPath = Get-CMakeCacheValue -CachePath (Join-Path $ProjectRoot 'build\CMakeCache.txt') -Name 'PYTHON'
    if ((-not [string]::IsNullOrWhiteSpace($pythonPath)) -and (Test-Path $pythonPath))
    {
        return (Convert-ToWindowsPath $pythonPath)
    }

    return $null
}

function Resolve-EspIdfToolsPath
{
    param(
        [string]$ProjectRoot
    )

    if ((-not [string]::IsNullOrWhiteSpace($env:IDF_TOOLS_PATH)) -and (Test-Path $env:IDF_TOOLS_PATH))
    {
        return (Convert-ToWindowsPath $env:IDF_TOOLS_PATH)
    }

    $cachePath = Join-Path $ProjectRoot 'build\CMakeCache.txt'
    $pythonPath = Get-CMakeCacheValue -CachePath $cachePath -Name 'PYTHON'
    if ($pythonPath -match '^(.*?)[/\\]python[/\\][^/\\]+[/\\]venv[/\\]Scripts[/\\]python\.exe$')
    {
        $candidate = Convert-ToWindowsPath $Matches[1]
        if (Test-Path $candidate)
        {
            return $candidate
        }
    }

    $projectDescription = Get-JsonFile (Join-Path $ProjectRoot 'build\project_description.json')
    if (($null -ne $projectDescription) -and ($projectDescription.c_compiler -match '^(.*?)[/\\](xtensa|riscv|esp-clang|cmake|ninja)[/\\]'))
    {
        $candidate = Convert-ToWindowsPath $Matches[1]
        if (Test-Path $candidate)
        {
            return $candidate
        }
    }

    $defaultToolsPath = 'C:\Espressif\tools'
    if (Test-Path $defaultToolsPath)
    {
        return $defaultToolsPath
    }

    return $null
}

function Resolve-EspIdfVersion
{
    param(
        [string]$ProjectRoot
    )

    $projectDescription = Get-JsonFile (Join-Path $ProjectRoot 'build\project_description.json')
    if (($null -ne $projectDescription) -and (-not [string]::IsNullOrWhiteSpace($projectDescription.git_revision)))
    {
        return ($projectDescription.git_revision -replace '^v', '')
    }

    $configEnvironment = Get-JsonFile (Join-Path $ProjectRoot 'build\config.env')
    if (($null -ne $configEnvironment) -and (-not [string]::IsNullOrWhiteSpace($configEnvironment.IDF_VERSION)))
    {
        return $configEnvironment.IDF_VERSION
    }

    return $null
}

function Resolve-EspIdfProfile
{
    param(
        [AllowNull()]
        [string]$IdfToolsPath,

        [AllowNull()]
        [string]$IdfVersion
    )

    $profileRoots = @()
    if (-not [string]::IsNullOrWhiteSpace($IdfToolsPath))
    {
        $profileRoots += $IdfToolsPath
    }

    $profileRoots += 'C:\Espressif\tools'
    $profileRoots = $profileRoots | Select-Object -Unique

    if (-not [string]::IsNullOrWhiteSpace($IdfVersion))
    {
        foreach ($profileRoot in $profileRoots)
        {
            $versionedProfile = Join-Path $profileRoot "Microsoft.v$IdfVersion.PowerShell_profile.ps1"
            if (Test-Path $versionedProfile)
            {
                return $versionedProfile
            }
        }
    }

    $profiles = @()
    foreach ($profileRoot in $profileRoots)
    {
        $profilePattern = Join-Path $profileRoot 'Microsoft.v*.PowerShell_profile.ps1'
        $profiles += Get-ChildItem -Path $profilePattern -ErrorAction SilentlyContinue
    }

    $profiles = $profiles | Sort-Object -Property Name -Descending
    if ($profiles.Count -gt 0)
    {
        return $profiles[0].FullName
    }

    return $null
}

function Initialize-EspIdfEnvironmentFromMetadata
{
    param(
        [string]$ProjectRoot,
        [string]$EspIdfPath,
        [AllowNull()]
        [string]$EspIdfToolsPath,
        [AllowNull()]
        [string]$EspIdfVersion
    )

    if ([string]::IsNullOrWhiteSpace($env:PROCESSOR_ARCHITECTURE))
    {
        $env:PROCESSOR_ARCHITECTURE = 'AMD64'
    }

    $pythonPath = Resolve-EspIdfPythonPath -ProjectRoot $ProjectRoot
    if ([string]::IsNullOrWhiteSpace($pythonPath))
    {
        Write-Error "Unable to locate ESP-IDF Python. Install ESP-IDF tools or run a successful build to refresh build\CMakeCache.txt."
        exit 1
    }

    $pythonScriptsPath = Split-Path -Parent $pythonPath
    $pythonEnvPath = Split-Path -Parent $pythonScriptsPath
    $env:IDF_PATH = $EspIdfPath
    $env:IDF_PYTHON_ENV_PATH = $pythonEnvPath

    if (-not [string]::IsNullOrWhiteSpace($EspIdfToolsPath))
    {
        $env:IDF_TOOLS_PATH = $EspIdfToolsPath
    }

    if (-not [string]::IsNullOrWhiteSpace($EspIdfVersion))
    {
        $versionParts = $EspIdfVersion -split '\.'
        if ($versionParts.Count -ge 2)
        {
            $env:ESP_IDF_VERSION = "$($versionParts[0]).$($versionParts[1])"
        }
        else
        {
            $env:ESP_IDF_VERSION = $EspIdfVersion
        }
    }

    $cachePath = Join-Path $ProjectRoot 'build\CMakeCache.txt'
    $pathEntries = @(Get-CMakeCacheToolDirectories -CachePath $cachePath)
    $pathEntries += $pythonScriptsPath
    Add-PathEntries -Entries $pathEntries

    $global:EspIdfSkillPythonPath = $pythonPath
    $global:EspIdfSkillIdfPyPath = Join-Path $EspIdfPath 'tools\idf.py'
    $global:EspIdfSkillEsptoolPath = Join-Path $EspIdfPath 'components\esptool_py\esptool\esptool.py'
    $global:EspIdfSkillEspefusePath = Join-Path $EspIdfPath 'components\esptool_py\esptool\espefuse.py'
    $global:EspIdfSkillEspsecurePath = Join-Path $EspIdfPath 'components\esptool_py\esptool\espsecure.py'
    $global:EspIdfSkillOtatoolPath = Join-Path $EspIdfPath 'components\app_update\otatool.py'
    $global:EspIdfSkillParttoolPath = Join-Path $EspIdfPath 'components\partition_table\parttool.py'

    function global:Invoke-idfpy
    {
        & $global:EspIdfSkillPythonPath $global:EspIdfSkillIdfPyPath @args
    }

    function global:esptool.py
    {
        & $global:EspIdfSkillPythonPath $global:EspIdfSkillEsptoolPath @args
    }

    function global:espefuse.py
    {
        & $global:EspIdfSkillPythonPath $global:EspIdfSkillEspefusePath @args
    }

    function global:espsecure.py
    {
        & $global:EspIdfSkillPythonPath $global:EspIdfSkillEspsecurePath @args
    }

    function global:otatool.py
    {
        & $global:EspIdfSkillPythonPath $global:EspIdfSkillOtatoolPath @args
    }

    function global:parttool.py
    {
        & $global:EspIdfSkillPythonPath $global:EspIdfSkillParttoolPath @args
    }

    New-Alias -Name idf.py -Value Invoke-idfpy -Force -Scope Global

    $activateScript = Join-Path $pythonEnvPath 'Scripts\Activate.ps1'
    if (Test-Path $activateScript)
    {
        . $activateScript
    }

    Write-Host 'IDF PowerShell Environment'
    Write-Host '-------------------------'
    Write-Host 'Environment variables set:'
    Write-Host "IDF_PATH: $env:IDF_PATH"
    Write-Host "IDF_TOOLS_PATH: $env:IDF_TOOLS_PATH"
    Write-Host "IDF_PYTHON_ENV_PATH: $env:IDF_PYTHON_ENV_PATH"
    Write-Host ''
    Write-Host 'Custom commands available:'
    Write-Host 'idf.py - Use this to run IDF commands (e.g., idf.py build)'
    Write-Host 'esptool.py'
    Write-Host 'espefuse.py'
    Write-Host 'espsecure.py'
    Write-Host 'otatool.py'
    Write-Host 'parttool.py'
    Write-Host ''
    Write-Host 'Python environment activated.'
    Write-Host 'You can now use IDF commands and Python tools.'
}

function Initialize-EspIdfEnvironment
{
    param(
        [string]$ProjectRoot
    )

    # build.cmd 可能从 Git Bash/MSYS 外壳启动。ESP-IDF 在检测到 MSYSTEM 时会提前退出，
    # 且某些 PowerShell profile 不会把该提前退出转换为非零状态，导致脚本误报构建成功。
    Remove-Item Env:MSYSTEM -ErrorAction SilentlyContinue

    # Codex desktop shells may omit PROCESSOR_ARCHITECTURE, which makes ESP-IDF
    # resolve the host platform as "Windows-" and abort before CMake starts.
    if ([string]::IsNullOrWhiteSpace($env:PROCESSOR_ARCHITECTURE))
    {
        $env:PROCESSOR_ARCHITECTURE = 'AMD64'
    }

    $espIdfPath = Resolve-EspIdfPath -ProjectRoot $ProjectRoot
    if (-not [string]::IsNullOrWhiteSpace($espIdfPath))
    {
        $env:IDF_PATH = $espIdfPath

        $espIdfToolsPath = Resolve-EspIdfToolsPath -ProjectRoot $ProjectRoot
        if (-not [string]::IsNullOrWhiteSpace($espIdfToolsPath))
        {
            $env:IDF_TOOLS_PATH = $espIdfToolsPath
        }

        $espIdfVersion = Resolve-EspIdfVersion -ProjectRoot $ProjectRoot
        $espIdfProfile = Resolve-EspIdfProfile -IdfToolsPath $espIdfToolsPath -IdfVersion $espIdfVersion
        if (-not [string]::IsNullOrWhiteSpace($espIdfProfile))
        {
            Write-Host "Activating ESP-IDF environment from profile: $espIdfProfile" -ForegroundColor Cyan
            & $espIdfProfile
            return
        }

        Write-Host "Activating ESP-IDF environment from build metadata." -ForegroundColor Cyan
        Initialize-EspIdfEnvironmentFromMetadata -ProjectRoot $ProjectRoot -EspIdfPath $espIdfPath -EspIdfToolsPath $espIdfToolsPath -EspIdfVersion $espIdfVersion
        return
    }

    $espIdfProfile = Resolve-EspIdfProfile -IdfToolsPath $null -IdfVersion $null
    if (-not [string]::IsNullOrWhiteSpace($espIdfProfile))
    {
        Write-Host "Activating ESP-IDF environment from profile: $espIdfProfile" -ForegroundColor Cyan
        & $espIdfProfile
        return
    }

    Write-Error "Unable to locate ESP-IDF. Set IDF_PATH or run once after a successful ESP-IDF build so build metadata is available."
    exit 1
}
