@{
    GUID = '54190442-b882-4aea-b8a6-a65f9d56026c'
    RootModule = '.\OpenConsole.psm1'
    ModuleVersion = '0.0.1'
    # CompatiblePSEditions = @()

    Author = 'Windows Console Team'
    CompanyName = 'Microsoft Corporation'
    Copyright = '(c) Microsoft Corporation.'

    # NestedModules = @()

    CmdletsToExport = @()
    VariablesToExport = @()
    AliasesToExport = @()
    FunctionsToExport = @(
        'Set-MsbuildDevEnvironment',
        'Invoke-OpenConsoleTests',
        'Invoke-OpenConsoleBuild',
        'Save-DartBuildArtifacts',
        'Start-OpenConsole',
        'Sync-PreviewReleaseNotesToStable',
        'Debug-OpenConsole',
        'Invoke-CodeFormat',
        'Invoke-XamlFormat',
        'Test-XamlFormat',
        'Find-OpenConsoleRoot',
        'Get-Git2GitIgnoresAsExcludes',
        'New-ConhostIngestionArchive'
    )
    PrivateData = @{
        PSData = @{
        }
    }
}

