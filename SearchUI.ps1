Add-Type -AssemblyName PresentationFramework
Add-Type -AssemblyName System.Windows.Forms

$xaml = @"
<Window xmlns="http://schemas.microsoft.com/winfx/2006/xaml/presentation"
        xmlns:x="http://schemas.microsoft.com/winfx/2006/xaml"
        Title="Offline Semantic Search Engine" Height="600" Width="800"
        Background="#f0f0f0">
    <Grid Margin="10">
        <Grid.RowDefinitions>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="150"/>
            <RowDefinition Height="Auto"/>
            <RowDefinition Height="*"/>
        </Grid.RowDefinitions>

        <StackPanel Grid.Row="0" Orientation="Horizontal" Margin="0,0,0,10">
            <Button Name="BtnAddFolder" Content="Add Folder/Drive" Width="120" Height="30" Margin="0,0,10,0"/>
            <Button Name="BtnRemoveFolder" Content="Remove Selected" Width="120" Height="30" Margin="0,0,10,0"/>
            <Button Name="BtnIndex" Content="Update Index" Width="120" Height="30" Background="#28a745" Foreground="White" FontWeight="Bold"/>
        </StackPanel>

        <ListBox Name="ListFolders" Grid.Row="1" Margin="0,0,0,10"/>

        <Grid Grid.Row="2" Margin="0,0,0,10">
            <Grid.ColumnDefinitions>
                <ColumnDefinition Width="*"/>
                <ColumnDefinition Width="Auto"/>
            </Grid.ColumnDefinitions>
            <TextBox Name="TxtQuery" Grid.Column="0" Height="30" FontSize="14" Padding="5" VerticalContentAlignment="Center"/>
            <Button Name="BtnSearch" Grid.Column="1" Content="Search" Width="100" Height="30" Margin="10,0,0,0" Background="#0078D7" Foreground="White" FontWeight="Bold"/>
        </Grid>

        <TextBox Name="TxtResults" Grid.Row="3" IsReadOnly="True" VerticalScrollBarVisibility="Auto" HorizontalScrollBarVisibility="Auto" AcceptsReturn="True" TextWrapping="Wrap" FontFamily="Consolas" FontSize="13" Padding="10"/>
    </Grid>
</Window>
"@

$reader = (New-Object System.Xml.XmlNodeReader([xml]$xaml))
$window = [Windows.Markup.XamlReader]::Load($reader)

$btnAddFolder = $window.FindName("BtnAddFolder")
$btnRemoveFolder = $window.FindName("BtnRemoveFolder")
$btnIndex = $window.FindName("BtnIndex")
$listFolders = $window.FindName("ListFolders")
$txtQuery = $window.FindName("TxtQuery")
$btnSearch = $window.FindName("BtnSearch")
$txtResults = $window.FindName("TxtResults")

$btnAddFolder.Add_Click({
    $dialog = New-Object System.Windows.Forms.FolderBrowserDialog
    $dialog.Description = "Select a folder or drive to index"
    if ($dialog.ShowDialog() -eq [System.Windows.Forms.DialogResult]::OK) {
        $listFolders.Items.Add($dialog.SelectedPath)
    }
})

$btnRemoveFolder.Add_Click({
    if ($listFolders.SelectedIndex -ge 0) {
        $listFolders.Items.RemoveAt($listFolders.SelectedIndex)
    }
})

$btnIndex.Add_Click({
    if ($listFolders.Items.Count -eq 0) {
        [System.Windows.MessageBox]::Show("Please add at least one folder or drive.")
        return
    }

    $txtResults.Text = "Indexing in progress... This will use a lot of CPU and take time for large folders.`r`n"
    $btnIndex.IsEnabled = $false
    $btnSearch.IsEnabled = $false
    [System.Windows.Forms.Application]::DoEvents()

    $mainExe = Join-Path $PSScriptRoot "main.exe"
    
    $pinfo = New-Object System.Diagnostics.ProcessStartInfo
    $pinfo.FileName = $mainExe
    $pinfo.UseShellExecute = $false
    $pinfo.RedirectStandardOutput = $true
    $pinfo.RedirectStandardError = $true
    $pinfo.CreateNoWindow = $true
    $pinfo.WorkingDirectory = $PSScriptRoot
    
    $argsStr = "index"
    foreach ($item in $listFolders.Items) {
        $argsStr += " `"$item`""
    }
    $pinfo.Arguments = $argsStr

    $p = [System.Diagnostics.Process]::Start($pinfo)
    
    # Keep UI responsive and read live output
    while (-not $p.HasExited) {
        $line = $p.StandardOutput.ReadLine()
        if ($line) {
            $txtResults.AppendText($line + "`r`n")
            $txtResults.ScrollToEnd()
        }
        [System.Windows.Forms.Application]::DoEvents()
        Start-Sleep -Milliseconds 10
    }
    
    # Drain remaining output
    $indexOut = $p.StandardOutput.ReadToEnd()
    if ($indexOut) {
        $txtResults.AppendText($indexOut + "`r`n")
        $txtResults.ScrollToEnd()
    }
    $indexErr = $p.StandardError.ReadToEnd()

    if ($p.ExitCode -ne 0) {
        $txtResults.AppendText("Indexing Failed.`r`nErrors:`r`n$indexErr")
    } else {
        $txtResults.AppendText("Indexing Complete.`r`n")
    }
    $btnIndex.IsEnabled = $true
    $btnSearch.IsEnabled = $true
})

$btnSearch.Add_Click({
    if ([string]::IsNullOrWhiteSpace($txtQuery.Text)) {
        [System.Windows.MessageBox]::Show("Please enter a search query.")
        return
    }

    $txtResults.Text = "Searching...`r`n"
    $btnSearch.IsEnabled = $false
    [System.Windows.Forms.Application]::DoEvents()

    $mainExe = Join-Path $PSScriptRoot "main.exe"
    
    $pinfo2 = New-Object System.Diagnostics.ProcessStartInfo
    $pinfo2.FileName = $mainExe
    $pinfo2.UseShellExecute = $false
    $pinfo2.RedirectStandardOutput = $true
    $pinfo2.RedirectStandardError = $true
    $pinfo2.CreateNoWindow = $true
    $pinfo2.WorkingDirectory = $PSScriptRoot
    $pinfo2.Arguments = "search `"$($txtQuery.Text)`""

    $p2 = [System.Diagnostics.Process]::Start($pinfo2)
    
    while (-not $p2.HasExited) {
        [System.Windows.Forms.Application]::DoEvents()
        Start-Sleep -Milliseconds 50
    }

    $searchOut = $p2.StandardOutput.ReadToEnd()
    $txtResults.Text = $searchOut
    $btnSearch.IsEnabled = $true
})

$window.ShowDialog()
