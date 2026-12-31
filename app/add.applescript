-- Add to iTunes: marks Opus files, then hands them to iTunes. English and French messages.
on tr(en, fr)
	if (user locale of (get system info)) starts with "fr" then return fr
	return en
end tr

on run
	try
		set choice to choose folder with prompt tr("Folder of Opus music to add to iTunes:", "Dossier de musique Opus à ajouter à iTunes :")
	on error number -128
		return
	end try
	process({choice})
end run

on open theItems
	process(theItems)
end open

on process(theItems)
	set tool to quoted form of (POSIX path of (path to me) & "Contents/Resources/mark")
	set args to ""
	repeat with i in theItems
		set args to args & " " & quoted form of (POSIX path of (contents of i))
	end repeat
	try
		with timeout of 3600 seconds
			set r to do shell script tool & args
		end timeout
	on error m
		display alert tr("The files could not be prepared", "Impossible de préparer les fichiers") message m as critical
		return
	end try
	set good to (word 1 of r) as integer
	set failed to (word 2 of r) as integer
	if good > 0 then
		tell application "iTunes"
			launch
			with timeout of 36000 seconds
				repeat with i in theItems
					add (contents of i)
				end repeat
			end timeout
		end tell
	end if
	if failed > 0 then
		display alert tr("Files not prepared: ", "Fichiers non préparés : ") & failed message tr("Their disk may be read-only. Copy them to this Mac first.", "Leur disque est peut-être en lecture seule. Copiez-les d'abord sur ce Mac.")
	else if good = 0 then
		display alert tr("No Opus files found.", "Aucun fichier Opus trouvé.")
	end if
end process
