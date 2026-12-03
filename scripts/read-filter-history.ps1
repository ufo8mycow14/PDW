Set-StrictMode -Version Latest

if (-not ('PdwFilterHistorySqlite' -as [type])) {
	Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class PdwFilterHistorySqlite
{
	private const string Dll = "winsqlite3.dll";
	private const int Ok = 0;
	private const int Row = 100;
	private const int Done = 101;
	private const int OpenReadOnly = 0x00000001;
	private const int OpenFullMutex = 0x00010000;
	private static readonly IntPtr Transient = new IntPtr(-1);

	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_open_v2(byte[] path, out IntPtr database, int flags, IntPtr vfs);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_close_v2(IntPtr database);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_busy_timeout(IntPtr database, int milliseconds);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_prepare_v2(IntPtr database, byte[] sql, int length, out IntPtr statement, IntPtr tail);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_step(IntPtr statement);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_finalize(IntPtr statement);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_bind_text(IntPtr statement, int index, byte[] value, int length, IntPtr destructor);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_bind_int(IntPtr statement, int index, int value);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern IntPtr sqlite3_column_text(IntPtr statement, int column);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_column_bytes(IntPtr statement, int column);
	[DllImport(Dll, CallingConvention = CallingConvention.Cdecl)]
	private static extern int sqlite3_column_int(IntPtr statement, int column);

	private static byte[] Utf8Z(string value)
	{
		byte[] bytes = Encoding.UTF8.GetBytes(value);
		byte[] terminated = new byte[bytes.Length + 1];
		Buffer.BlockCopy(bytes, 0, terminated, 0, bytes.Length);
		return terminated;
	}

	private static string Column(IntPtr statement, int column)
	{
		IntPtr value = sqlite3_column_text(statement, column);
		if (value == IntPtr.Zero) return String.Empty;
		int length = sqlite3_column_bytes(statement, column);
		byte[] bytes = new byte[length];
		if (length > 0) Marshal.Copy(value, bytes, 0, length);
		return Encoding.UTF8.GetString(bytes);
	}

	private static IntPtr Prepare(IntPtr database, string sql)
	{
		IntPtr statement;
		int result = sqlite3_prepare_v2(database, Utf8Z(sql), -1, out statement, IntPtr.Zero);
		if (result != Ok) throw new InvalidOperationException("The PDW history query could not be prepared.");
		return statement;
	}

	private static IntPtr OpenVerifiedDatabase(string path)
	{
		IntPtr database = IntPtr.Zero;
		IntPtr statement = IntPtr.Zero;
		try
		{
			int opened = sqlite3_open_v2(Utf8Z(path), out database, OpenReadOnly | OpenFullMutex, IntPtr.Zero);
			if (opened != Ok) throw new InvalidOperationException("Could not open history database read-only.");
			if (sqlite3_busy_timeout(database, 3000) != Ok)
				throw new InvalidOperationException("Could not set the bounded history read timeout.");
			statement = Prepare(database, "PRAGMA application_id;");
			int result = sqlite3_step(statement);
			if (result != Row || Column(statement, 0) != "1346656049")
				throw new InvalidOperationException("The selected SQLite file is not a PDW Message History database.");
			if (sqlite3_finalize(statement) != Ok) throw new InvalidOperationException("Could not close the PDW identity query.");
			statement = IntPtr.Zero;
			IntPtr verifiedDatabase = database;
			database = IntPtr.Zero;
			return verifiedDatabase;
		}
		finally
		{
			if (statement != IntPtr.Zero) sqlite3_finalize(statement);
			if (database != IntPtr.Zero) sqlite3_close_v2(database);
		}
	}

	public static List<string[]> Read(string path, string fromUtc, string toUtc, int maximumRows)
	{
		IntPtr database = IntPtr.Zero;
		IntPtr statement = IntPtr.Zero;
		try
		{
			database = OpenVerifiedDatabase(path);
			int result;

			const string sql = "SELECT substr(received_utc,1,25),substr(mode,1,65),substr(address,1,19)," +
				"substr(message,1,4097),length(received_utc),length(mode),length(address),length(message) FROM message_history " +
				"WHERE received_utc>=? AND received_utc<=? AND message<>'' " +
				"ORDER BY received_utc,id LIMIT ?;";
			statement = Prepare(database, sql);
			if (sqlite3_bind_text(statement, 1, Utf8Z(fromUtc), -1, Transient) != Ok ||
				sqlite3_bind_text(statement, 2, Utf8Z(toUtc), -1, Transient) != Ok ||
				sqlite3_bind_int(statement, 3, checked(maximumRows + 1)) != Ok)
				throw new InvalidOperationException("Could not bind the bounded PDW history query.");

			List<string[]> rows = new List<string[]>();
			while ((result = sqlite3_step(statement)) == Row)
			{
				if (rows.Count == maximumRows)
					throw new InvalidOperationException("History row limit exceeded; narrow the UTC time range.");
				int receivedLength = sqlite3_column_int(statement, 4);
				int protocolLength = sqlite3_column_int(statement, 5);
				int addressLength = sqlite3_column_int(statement, 6);
				int messageLength = sqlite3_column_int(statement, 7);
				if (receivedLength < 1 || receivedLength > 24 || protocolLength < 1 || protocolLength > 64 ||
					addressLength < 1 || addressLength > 18 || messageLength < 1 || messageLength > 4096)
					throw new InvalidOperationException("A PDW history row exceeds the supported field-size limits.");
				rows.Add(new string[] { Column(statement, 0), Column(statement, 1), Column(statement, 2), Column(statement, 3) });
			}
			if (result != Done) throw new InvalidOperationException("PDW history read failed.");
			return rows;
		}
		finally
		{
			if (statement != IntPtr.Zero) sqlite3_finalize(statement);
			if (database != IntPtr.Zero) sqlite3_close_v2(database);
		}
	}

	public static List<string[]> ReadCapcodes(string path, int maximumRows)
	{
		IntPtr database = IntPtr.Zero;
		IntPtr statement = IntPtr.Zero;
		try
		{
			database = OpenVerifiedDatabase(path);
			const string flexMode = "(upper(mode)='FLEX' OR upper(mode) GLOB 'FLEX-?*' OR upper(mode) GLOB 'FLEX ?*')";
			const string pocsagMode = "(upper(mode)='POCSAG' OR upper(mode) GLOB 'POCSAG-?*' OR upper(mode) GLOB 'POCSAG ?*')";
			const string sql = "SELECT DISTINCT CASE WHEN " + flexMode + " THEN 'FLEX' ELSE 'POCSAG' END," +
				"address FROM message_history WHERE ((" + flexMode + " AND length(address) IN (7,9)) OR " +
				"(" + pocsagMode + " AND length(address)=7)) AND address NOT GLOB '*[^0-9]*' " +
				"ORDER BY 1,2 LIMIT ?;";
			statement = Prepare(database, sql);
			if (sqlite3_bind_int(statement, 1, checked(maximumRows + 1)) != Ok)
				throw new InvalidOperationException("Could not bind the bounded capcode query.");
			List<string[]> rows = new List<string[]>();
			int result;
			while ((result = sqlite3_step(statement)) == Row)
			{
				if (rows.Count == maximumRows)
					throw new InvalidOperationException("Distinct capcode limit exceeded.");
				rows.Add(new string[] { Column(statement, 0), Column(statement, 1) });
			}
			if (result != Done) throw new InvalidOperationException("PDW capcode history read failed.");
			return rows;
		}
		finally
		{
			if (statement != IntPtr.Zero) sqlite3_finalize(statement);
			if (database != IntPtr.Zero) sqlite3_close_v2(database);
		}
	}
}
'@
}

function Read-PdwFilterHistory {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true)]
		[ValidateNotNullOrEmpty()]
		[string]$Path,
		[Parameter(Mandatory = $true)]
		[DateTimeOffset]$FromUtc,
		[Parameter(Mandatory = $true)]
		[DateTimeOffset]$ToUtc,
		[ValidateRange(1, 1000000)]
		[int]$MaximumRows = 100000
	)
	$resolvedPath = [System.IO.Path]::GetFullPath($Path)
	if (-not [System.IO.File]::Exists($resolvedPath)) {
		throw 'The PDW Message History database file does not exist.'
	}
	if ($FromUtc -gt $ToUtc) { throw 'The UTC start time must not be later than the UTC end time.' }
	$fromValue = $FromUtc.ToUniversalTime().ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", [Globalization.CultureInfo]::InvariantCulture)
	$toValue = $ToUtc.ToUniversalTime().ToString("yyyy-MM-dd'T'HH:mm:ss.fff'Z'", [Globalization.CultureInfo]::InvariantCulture)
	$rows = [PdwFilterHistorySqlite]::Read($resolvedPath, $fromValue, $toValue, $MaximumRows)
	foreach ($row in $rows) {
		$received = [DateTimeOffset]::MinValue
		[ string[] ]$timestampFormats = @("yyyy-MM-dd'T'HH:mm:ss.fff'Z'")
		if (-not [DateTimeOffset]::TryParseExact([string]$row[0],
			$timestampFormats,
			[Globalization.CultureInfo]::InvariantCulture,
			[Globalization.DateTimeStyles]::AssumeUniversal -bor [Globalization.DateTimeStyles]::AdjustToUniversal,
			[ref]$received)) {
			throw 'A PDW history row has an unsupported UTC timestamp format.'
		}
		$protocol = [string]$row[1]
		[pscustomobject]@{
			Received = $received
			Protocol = $protocol
			Capcode = [string]$row[2]
			Message = [string]$row[3]
		}
	}
}

function Read-PdwFilterHistoryCapcodes {
	[CmdletBinding()]
	param(
		[Parameter(Mandatory = $true)]
		[ValidateNotNullOrEmpty()]
		[string]$Path,
		[ValidateRange(1, 100000)]
		[int]$MaximumRows = 100000
	)
	$resolvedPath = [System.IO.Path]::GetFullPath($Path)
	if (-not [System.IO.File]::Exists($resolvedPath)) {
		throw 'The PDW Message History database file does not exist.'
	}
	$rows = [PdwFilterHistorySqlite]::ReadCapcodes($resolvedPath, $MaximumRows)
	foreach ($row in $rows) {
		[pscustomobject]@{
			Protocol = [string]$row[0]
			Capcode = [string]$row[1]
		}
	}
}
