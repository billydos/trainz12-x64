// Decompiles every non-thunk function of the current program into <out dir>/<program>.c,
// one block per function headed by its address, signature source and size.
// Out dir comes from the script argument, default D:/trainz12-decomp/decomp.
// Optional second argument: file of selected function entry VAs, one per line.
// Optional third argument: per-function timeout in seconds (default 60).
//@category Trainz

import java.io.File;
import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashSet;
import java.util.Set;

import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileOptions;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;

public class DecompileAll extends GhidraScript {
	@Override
	protected void run() throws Exception {
		String[] args = getScriptArgs();
		int seconds = args.length > 2 ? Integer.parseInt(args[2]) : 60;
		if (seconds <= 0) throw new IllegalArgumentException("Expected a positive timeout");
		File dir = new File(args.length > 0 ? args[0] : "D:/trainz12-decomp/decomp");
		dir.mkdirs();
		File out = new File(dir, currentProgram.getName() + ".c");
		Set<String> selected = null;
		if (args.length > 1) {
			selected = new HashSet<>();
			for (String va : Files.readAllLines(Path.of(args[1]))) {
				if (!va.matches("[0-9a-f]{8}") || !selected.add(va))
					throw new IllegalArgumentException("Invalid or duplicate VA: " + va);
			}
			if (selected.isEmpty()) throw new IllegalArgumentException("Empty function selection");
		}

		DecompInterface ifc = new DecompInterface();
		ifc.setOptions(new DecompileOptions());
		ifc.toggleCCode(true);
		ifc.toggleSyntaxTree(false);
		ifc.setSimplificationStyle("decompile");
		if (!ifc.openProgram(currentProgram)) {
			throw new IllegalStateException("Decompiler open failed: " + ifc.getLastMessage());
		}
		int ok = 0, failed = 0;
		try (PrintWriter w = new PrintWriter(out, "UTF-8");
			 PrintWriter flow = selected == null ? null : new PrintWriter(new File(dir, "failed-flow.tsv"), "UTF-8")) {
			if (flow != null) flow.println("entry\tsite\tinstruction\tfallthrough\tflows");
			FunctionIterator it = currentProgram.getFunctionManager().getFunctions(true);
			while (it.hasNext() && !monitor.isCancelled()) {
				Function f = it.next();
				if (f.isThunk() || f.isExternal()) continue;
				if (selected != null && !selected.remove(f.getEntryPoint().toString())) continue;
				w.printf("%n// ==== %s  %s  [%s, %d bytes]%n", f.getEntryPoint(), f.getName(true),
					f.getSymbol().getSource(), f.getBody().getNumAddresses());
				DecompileResults r = ifc.decompileFunction(f, seconds, monitor);
				var body = r != null && r.decompileCompleted() ? r.getDecompiledFunction() : null;
				if (body != null && !body.getC().isBlank()) {
					if (selected != null && r.getErrorMessage() != null && !r.getErrorMessage().isBlank())
						w.println("// DECOMPILE WARNING: " + r.getErrorMessage().replace('\n', ' '));
					w.print(body.getC());
					ok++;
				} else {
					w.printf("// DECOMPILE FAILED: %s%n", r == null ? "null" : r.getErrorMessage());
					if (flow != null) {
						for (var ins : currentProgram.getListing().getInstructions(f.getBody(), true))
							flow.printf("%s\t%s\t%s\t%s\t%s%n", f.getEntryPoint(), ins.getAddress(), ins,
								ins.getFallThrough(), java.util.Arrays.toString(ins.getFlows()));
					}
					failed++;
				}
			}
			if (w.checkError() || flow != null && flow.checkError())
				throw new java.io.IOException("Incomplete export: " + out);
			monitor.checkCancelled();
			if (selected != null && !selected.isEmpty())
				throw new IllegalArgumentException("Unprocessed entries: " + selected);
		} finally {
			ifc.dispose();
		}
		println(String.format("DECOMP %s ok=%d failed=%d -> %s", currentProgram.getName(), ok, failed, out));
	}
}
