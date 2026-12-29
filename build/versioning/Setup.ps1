[CmdletBinding()]
Param (
    [String]$ProjectDirectory,
    [String[]]$ExcludedBranchesFromBuildNumber,
    [String]$MSBuildArgs
)

Function Set-BuildSystemVariable {
    Param (
        [Parameter(Mandatory=$True, Position=0)]
        [String]$Variable,

        [Parameter(Mandatory=$True, Position=1)]
        [String]$Value
    )
    Write-Verbose ("Setting {0} = {1}" -f ($Variable, $Value))
    If (-Not [String]::IsNullOrEmpty($Env:AGENT_ID)) {
        # Azure DevOps
        Write-Host ("##vso[task.setvariable variable={0};]{1}" -f ($Variable, $Value))
    } ElseIf (-Not [String]::IsNullOrEmpty($Env:GITHUB_ENV)) {
        # GitHub
        ("{0}={1}" -f $Variable, $Value) >> $Env:GITHUB_ENV
    } Else {
        # PowerShell (copy and paste to test)
        Write-Host "Set-Item Env:/$Variable `"$Value`""
    }
    Set-Item "Env:/$Variable" $Value

}

Function Set-VSBuildNumber {
    Param (
        [Parameter(Mandatory=$True, Position=0)]
        [String]$BuildNumber
    )
    Write-Host ("##vso[build.updatebuildnumber]{0}" -f ($BuildNumber))
}

Function Get-BuildSystemBuildNumber {
    If (-Not [String]::IsNullOrEmpty($Env:BUILD_BUILDNUMBER)) {
        $Env:BUILD_BUILDNUMBER
        Return
    }

    # This is not ideal, because if two legs of the build
    # run on different days (uncommon but not impossible),
    # they will calculate different version numbers. Prefer
    # to use the prepare-azure-devops-version GitHub workflow.
    If (-Not [String]::IsNullOrEmpty($Env:GITHUB_RUN_NUMBER)) {
        $d = Get-Date
        "{0:d02}{1:d02}.{2:d02}{3:d03}" -f (
            ($d.Year % 100),
            $d.Month,
            $d.Day,
            [int]$Env:GITHUB_RUN_NUMBER
        )
        Return
    }

    "2601.1001" # January 1st, 2026, attempt #1
}

Function Get-BuildSystemSourceBranchName {
    If (-Not [String]::IsNullOrEmpty($Env:GITHUB_REF_NAME)) {
        $Env:GITHUB_REF_NAME
        Return
    }

    If (-Not [String]::IsNullOrEmpty($Env:BUILD_SOURCEBRANCHNAME)) {
        $Env:BUILD_SOURCEBRANCHNAME
        Return
    }

    "unknown"
}

If ([String]::IsNullOrEmpty($ProjectDirectory)) {
    $ProjectDirectory = $PWD.ToString()
}

### 0. Find MSBuild
$msbuildPath = & 'C:\Program Files (x86)\Microsoft Visual Studio\Installer\vswhere.exe' -products * -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe -nologo
If ([String]::IsNullorEmpty($msbuildPath)) {
    Throw "Could not locate MSBuild"
}

### 1. PARSE BUILD NUMBER FROM BUILD SYSTEM
$BuildNumber = Get-BuildSystemBuildNumber
$SourceBranch = Get-BuildSystemSourceBranchName
$BranchIsExcluded = If($SourceBranch -In $ExcludedBranchesFromBuildNumber) { $True } Else { $False }
If (-Not $BranchIsExcluded -And -Not $BuildNumber.EndsWith($SourceBranch)) {
    # Branch is not excluded and it's not already in the name
    $BuildNumber = "{0}-{1}" -f ($BuildNumber, $SourceBranch)
    Set-VSBuildNumber $BuildNumber
}

### 2. PARSE BUILD NUMBER FOR NUMBER AND REVISION
$match = [Regex]::Match($buildNumber, "(?<num>[\d]+)\.(?<rev>[\d]+)")
If ($match.Success) {
    $num = $match.Groups["num"].Value.TrimStart('0')
    $rev = $match.Groups["rev"].Value.TrimStart('0')
    Set-BuildSystemVariable VersionBuildNumber $num
    Set-BuildSystemVariable VersionBuildRevision $rev
    Set-BuildSystemVariable TFS_VersionNumber "$num.$rev"
}

### 3. EXTRACT VERSIONS FROM PROJECT
$semVerRegex = "(?<ver>(\d+\.){0,2}\d+(((\.\d+)|(-\w+)))?)" # TODO(DH) Terminal uses branch names w/ dots, change \w to [\w.] at end after testing
$binVerRegex = "(?<ver>(\d+\.){0,3}\d+)"
$matchers = @{
    "XesBinaryVersion" = $binVerRegex;
    "XesAssemblyVersion" = $binVerRegex;
    "XesSemanticVersion" = $semVerRegex;
    "XesNugetPackVersionNoBeta" = $semVerRegex;
    "XefAppxManifestVersion" = $binVerRegex;
}

& $msbuildPath (Join-Path $PSScriptRoot Microsoft.Windows.Common.Versioning.Extract.proj) `
    /nologo /nr:false "/p:ProjectDirectory=$ProjectDirectory" $MSBuildArgs `
    /t:XesVersionsEmit | ForEach-Object {
        $line = $_
        # This is a strict port of the C# logic; it is wildly inefficient but only happens once per build.
        $matchers.GetEnumerator() | ForEach-Object {
            $match = [Regex]::Match($line, $_.Name + "=" + $_.Value)
            If (-Not $match.Success) {
                Return
            }
            Set-BuildSystemVariable ("XES_" + $_.Name.Substring(3).ToUpper()) $match.Groups["ver"].Value
        }
    }

Set-BuildSystemVariable "XES_PACKAGEVERSIONNUMBER" $Env:XES_SEMANTICVERSION

# Set this for GitHub, so it can be used in the versioning targets
If ([String]::IsNullOrEmpty($Env:BUILD_SOURCEBRANCH)) {
    Set-BuildSystemVariable "BUILD_SOURCEBRANCHNAME" $SourceBranch
    If (-Not [String]::IsNullOrEmpty($Env:GITHUB_REF)) {
        Set-BuildSystemVariable "BUILD_SOURCEBRANCH" $Env:GITHUB_REF
    }
}

### 4. Install the redirector files
$mainProps = Join-Path $PSScriptRoot Microsoft.Windows.Common.Versioning.props
$mainTargets = Join-Path $PSScriptRoot Microsoft.Windows.Common.Versioning.targets

Set-Content -Path "${ProjectDirectory}\Directory.Build.props" -Encoding ASCII -Value @"
<?xml version="1.0" encoding="utf-8"?>
<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <Import Project="${mainProps}" />
  <PropertyGroup>
    <_MWTVParentDirectoryProps>`$([MSBuild]::GetPathOfFileAbove('Directory.Build.Props', '`$(MSBuildThisFileDirectory)../'))</_MWTVParentDirectoryProps>
  </PropertyGroup>
  <Import Condition="'`$(_MWTVParentDirectoryProps)'!='' and exists('`$(_MWTVParentDirectoryProps)')" Project="`$(_MWTVParentDirectoryProps)" />
</Project>
"@

Set-Content -Path "${ProjectDirectory}\Directory.Build.targets" -Encoding ASCII -Value @"
<?xml version="1.0" encoding="utf-8"?>
<Project ToolsVersion="4.0" xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <Import Project="${mainTargets}" />
  <PropertyGroup>
    <_MWTVParentDirectoryTargets>`$([MSBuild]::GetPathOfFileAbove('Directory.Build.Targets', '`$(MSBuildThisFileDirectory)../'))</_MWTVParentDirectoryTargets>
  </PropertyGroup>
  <Import Condition="'`$(_MWTVParentDirectoryTargets)'!='' and exists('`$(_MWTVParentDirectoryTargets)')" Project="`$(_MWTVParentDirectoryTargets)" />
</Project>
"@
