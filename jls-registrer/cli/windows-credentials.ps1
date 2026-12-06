$ErrorActionPreference = 'Stop'
$request = [Console]::In.ReadToEnd() | ConvertFrom-Json
if ($request.target -notmatch '^JLSRegistry:[a-f0-9]{64}$') { throw 'Invalid credential target.' }
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class JlsCredential {
 [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
 public struct Credential {
  public uint Flags, Type;
  public string TargetName, Comment;
  public System.Runtime.InteropServices.ComTypes.FILETIME LastWritten;
  public uint CredentialBlobSize;
  public IntPtr CredentialBlob;
  public uint Persist, AttributeCount;
  public IntPtr Attributes;
  public string TargetAlias, UserName;
 }
 [DllImport("advapi32.dll", EntryPoint="CredWriteW", CharSet=CharSet.Unicode, SetLastError=true)] public static extern bool Write(ref Credential credential,uint flags);
 [DllImport("advapi32.dll", EntryPoint="CredReadW", CharSet=CharSet.Unicode, SetLastError=true)] public static extern bool Read(string target,uint type,uint flags,out IntPtr credential);
 [DllImport("advapi32.dll", EntryPoint="CredDeleteW", CharSet=CharSet.Unicode, SetLastError=true)] public static extern bool Delete(string target,uint type,uint flags);
 [DllImport("advapi32.dll")] public static extern void CredFree(IntPtr credential);
}
'@
switch ($request.operation) {
 'write' {
   $bytes = [Text.Encoding]::UTF8.GetBytes([string]$request.secret)
   if ($bytes.Length -gt 2500) { throw 'Credential too large.' }
   $buffer = [Runtime.InteropServices.Marshal]::AllocCoTaskMem($bytes.Length)
   try {
     [Runtime.InteropServices.Marshal]::Copy($bytes,0,$buffer,$bytes.Length)
     $item = New-Object JlsCredential+Credential
     $item.Type=1; $item.TargetName=$request.target; $item.UserName='jlsr'; $item.Comment='JLS Registry CLI'; $item.CredentialBlobSize=$bytes.Length; $item.CredentialBlob=$buffer; $item.Persist=2
     if (-not [JlsCredential]::Write([ref]$item,0)) { throw "Credential Manager write failed: $([Runtime.InteropServices.Marshal]::GetLastWin32Error())" }
     @{ok=$true} | ConvertTo-Json -Compress
   } finally {
     [Array]::Clear($bytes,0,$bytes.Length)
     for ($i=0; $i -lt $item.CredentialBlobSize; $i++) { [Runtime.InteropServices.Marshal]::WriteByte($buffer,$i,0) }
     [Runtime.InteropServices.Marshal]::FreeCoTaskMem($buffer)
   }
 }
 'read' {
   $pointer=[IntPtr]::Zero
   if (-not [JlsCredential]::Read($request.target,1,0,[ref]$pointer)) {
     if ([Runtime.InteropServices.Marshal]::GetLastWin32Error() -eq 1168) { @{secret=$null} | ConvertTo-Json -Compress; break }
     throw 'Credential Manager read failed.'
   }
   try {
     $item=[Runtime.InteropServices.Marshal]::PtrToStructure($pointer,[type][JlsCredential+Credential])
     $bytes=New-Object byte[] $item.CredentialBlobSize
     [Runtime.InteropServices.Marshal]::Copy($item.CredentialBlob,$bytes,0,$bytes.Length)
     @{secret=[Text.Encoding]::UTF8.GetString($bytes)} | ConvertTo-Json -Compress
     [Array]::Clear($bytes,0,$bytes.Length)
   } finally { [JlsCredential]::CredFree($pointer) }
 }
 'delete' {
   if (-not [JlsCredential]::Delete($request.target,1,0) -and [Runtime.InteropServices.Marshal]::GetLastWin32Error() -ne 1168) { throw 'Credential Manager delete failed.' }
   @{ok=$true} | ConvertTo-Json -Compress
 }
 default { throw 'Unsupported credential operation.' }
}
