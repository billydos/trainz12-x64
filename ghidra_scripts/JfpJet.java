// Jet 61388: annotate a fresh project or export the saved Programs read-only.
//@category Trainz

import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;

public class JfpJet extends GhidraScript {
	private void annotate(Path dir) throws Exception {
		var skip = new ArrayList<String>();
		try (var log = new PrintWriter(Files.newBufferedWriter(dir.resolve("roots.tsv")))) {
			log.println("entry\tresult\towner");
			for (String line : Files.readAllLines(dir.resolve("seeds.tsv"))) {
				monitor.checkCancelled();
				String[] fields = line.split("\t", -1);
				var addr = toAddr(Long.parseLong(fields[0], 16));
				if (fields[1].equals("mixed")) skip.add(fields[0]);
				Function f = getFunctionAt(addr);
				if (f == null) {
					Function owner = getFunctionContaining(addr);
					if (owner != null) {
						log.printf("%s\tinside\t%s%n", addr, owner.getEntryPoint());
						continue;
					}
					if (!getMemoryBlock(addr).isExecute()) throw new IllegalArgumentException(line);
					disassemble(addr);
					f = createFunction(addr, null);
					log.printf("%s\t%s\t%n", addr, f == null ? "not-created" : "created");
				}
				if (f != null && !f.isThunk() && !fields[2].isEmpty()) {
					String old = f.getComment();
					f.setComment((old == null ? "" : old + "\n") + "JFP: " + fields[2]);
				}
			}
			if (log.checkError()) throw new java.io.IOException("Incomplete roots");
		}
		Path mixed = dir.resolve("mixed.txt");
		Files.write(mixed, skip);
		runScript("FixCdeclMembers.java", new String[]{dir.getParent().toString()});
		runScript("NameVtableFunctions.java", new String[]{dir.resolve("renamed.tsv").toString()});
	}

	private void export(Path dir) throws Exception {
		runScript("ExportFunctionStats.java", new String[]{dir.toString()});
		var entries = new ArrayList<String>();
		try (var w = new PrintWriter(Files.newBufferedWriter(dir.resolve("abi.tsv")));
			 var jumps = new PrintWriter(Files.newBufferedWriter(dir.resolve("jumps.tsv")))) {
			jumps.println("entry\ttarget");
			w.println("entry\tconvention\tfirst\tsignature");
			for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
				if (f.isExternal()) continue;
				if (f.isThunk()) {
					var target = f.getThunkedFunction(false);
					String name = target.isExternal() ? target.getName(true) :
						"0x" + Long.toHexString(target.getEntryPoint().subtract(currentProgram.getImageBase()));
					jumps.printf("%s\t%s%n", f.getEntryPoint(), name);
					continue;
				}
				entries.add(f.getEntryPoint().toString());
				w.printf("%s\t%s\t%s\t%s%n", f.getEntryPoint(), f.getCallingConventionName(),
					f.getParameterCount() == 0 ? "" : f.getParameter(0).getName(), f.getSignatureSource());
			}
			if (w.checkError() || jumps.checkError()) throw new java.io.IOException("Incomplete ABI");
		}
		try (var w = new PrintWriter(Files.newBufferedWriter(dir.resolve("owners.tsv")))) {
			w.println("entry\towner");
			for (String va : Files.readAllLines(dir.resolve("lookup.txt"))) {
				var addr = toAddr(Long.parseLong(va, 16));
				var f = getFunctionContaining(addr);
				if (f != null && !f.getEntryPoint().equals(addr))
					w.printf("%s\t%s%n", addr, f.getEntryPoint());
			}
			if (w.checkError()) throw new java.io.IOException("Incomplete owners");
		}
		Path selection = dir.resolve("entries.txt");
		Files.write(selection, entries);
		runScript("DecompileAll.java", new String[]{dir.toString(), selection.toString(), "300"});
	}

	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		String dll = currentProgram.getName();
		Path dir = Path.of(args[1], dll);
		String hash = currentProgram.getExecutableSHA256();
		if (!hash.equalsIgnoreCase(Files.readString(dir.resolve("sha256.txt")).trim()) ||
			currentProgram.getImageBase().getOffset() != 0x10000000L || currentProgram.getDefaultPointerSize() != 4)
			throw new IllegalArgumentException("Not the expected Win32 image: " + dll);
		println("JFP begin " + args[0] + " " + dll);
		switch (args[0]) {
			case "annotate" -> annotate(dir);
			case "export" -> export(dir);
			default -> throw new IllegalArgumentException(args[0]);
		}
		monitor.checkCancelled();
		println("JFP end " + args[0] + " " + dll + " " + hash);
	}
}
