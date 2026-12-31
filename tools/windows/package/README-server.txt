CoD2 Unbound dedicated server for x64 PCs running Windows 10 (build 19041 or later) or Windows 11
================================================

On Arm PCs: CoD2 Unbound has not been tested on Arm PCs. It runs here through Windows' x64 emulation and may not work as well as on an x64 PC.

1. Put the server ZIP, its matching .cat file and SHA256SUMS from the same
   official release in one folder. Open Windows PowerShell in that folder
   and run these commands before extracting the ZIP.

   $zips = @(Get-ChildItem -File 'CoD2-Unbound-*-windows-x64-server.zip')
   if ($zips.Count -ne 1) { throw 'Keep exactly one server ZIP in this folder.' }
   $zip = $zips[0].Name
   $cat = [IO.Path]::ChangeExtension($zip, '.cat')
   foreach ($file in $zip, $cat) {
       $entry = @(Get-Content -LiteralPath SHA256SUMS |
           Where-Object { $_ -match ('^[a-f0-9]{64}  ' + [regex]::Escape($file) + '$') })
       $actual = (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
       if ($entry.Count -ne 1 -or $actual -ine $entry[0].Substring(0, 64)) {
           throw "SHA-256 does not match for $file"
       }
       "SHA-256 matches for $file"
   }
   $signature = Get-AuthenticodeSignature -LiteralPath $cat
   $signature.Status
   if ($signature.Status -ne 'Valid' -or !$signature.SignerCertificate) {
       throw 'Windows could not verify the server catalogue.'
   }
   $signature.SignerCertificate.GetNameInfo('SimpleName', $false)

   A good result prints “SHA-256 matches” for both files, then “Valid” and
   the signer’s name. The name must match the signer shown on the same
   release’s Setup file under Properties > Digital Signatures. Stop if a
   checksum or the signature check fails, or if the signer differs.

   Extract the verified ZIP to a folder you manage. Keep the binaries
   separate from your licensed Call of Duty 2 installation and from your
   writable server files.
2. Make a folder under "%LOCALAPPDATA%\CoD2 Unbound\servers" for each instance.
   Within it create "main" and copy the supplied server.cfg there. Edit that
   copy to change the hostname, rotation or other settings.
3. Open Command Prompt in the extracted folder. Replace the example paths
   with your game-data directory and writable instance path.

   original\cod2_win32_ded.exe +set fs_basepath "D:/Games/Call of Duty 2" +set fs_homepath "%LOCALAPPDATA%/CoD2 Unbound/servers/lan" +set dedicated 1 +set net_port 28960 +exec server.cfg +map_rotate

   For CoD2x (1.4.6.8), replace original with cod2x. The game-data directory
   holds main\iw_00.iwd through main\iw_15.iwd and the localization archives.
   Command Prompt expands %LOCALAPPDATA% to your Windows app data folder.

4. UDP 28960 is conventional. Give simultaneous instances distinct ports. For
   LAN access allow inbound UDP on the selected port for the chosen executable
   in Windows Defender Firewall, scoped to the needed network and clients.
   A firewall rule may require an administrator. Use dedicated 2 and configure
   master servers and router forwarding only if you intend public hosting.
5. Type quit in the server console to stop. Instance configs, mods, downloads
   and logs are under the chosen writable directory. Keep a private RCON
   password in your config if you enable RCON. The default leaves RCON off.

Both editions can use the CoD2 Unbound CD Key credential for the same Windows
user. Keep it out of command lines and server config files. Keep all licensed
game data in the original game installation.

Uninstalling CoD2 Unbound from the same Windows account can move
"%LOCALAPPDATA%\CoD2 Unbound" to the Recycle Bin, with the servers in it.
The uninstaller asks first and names them. Choose "Keep my files" to keep them.

To update, stop the instance, verify the new download and extract its files
to a new folder. Start it with the same game and instance arguments. Keep
the old binaries until you have checked the new build.
