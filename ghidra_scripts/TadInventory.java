// Annotate a private 61388 project. Args: src/common/Commands.h, output directory.
//@category Trainz

import java.io.PrintWriter;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.*;
import java.util.regex.Pattern;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.data.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.SourceType;

public class TadInventory extends GhidraScript {
	private static final String STOCK = "7b066f745b6519f925a3d2e843650feb92a745be7100ea48c8d9caef2449cd2d";
	private static final SourceType SOURCE = SourceType.USER_DEFINED;
	private static final DataType WORD = UnsignedIntegerDataType.dataType;
	private static final DataType PTR = new PointerDataType(VoidDataType.dataType);
	private static final DataType BOOL = BooleanDataType.dataType;

	private Function name(int va, String label) throws Exception {
		Function f = getFunctionAt(toAddr(va));
		if (f == null || f.isThunk()) throw new IllegalStateException("Missing body: " + label);
		f.setName(label, SOURCE);
		return f;
	}

	private void signature(int va, String label, String abi, DataType result, Parameter... params) throws Exception {
		Function f = name(va, label);
		f.setCallingConvention(abi);
		f.replaceParameters(Function.FunctionUpdateType.DYNAMIC_STORAGE_ALL_PARAMS, true, SOURCE, params);
		f.setReturnType(result, SOURCE);
	}

	private Parameter arg(String label, DataType type) throws Exception {
		return new ParameterImpl(label, type, currentProgram, SOURCE);
	}

	private static void field(Structure s, int offset, DataType type, String label) {
		s.replaceAtOffset(offset, type, type.getLength(), label, null);
	}

	private void ensure(int va) throws Exception {
		var entry = toAddr(va);
		if (getFunctionAt(entry) == null) {
			if (getFunctionContaining(entry) != null || va < 0x401000 || va >= 0x5ca000)
				throw new IllegalStateException("Invalid entry " + entry);
			disassemble(entry);
			if (createFunction(entry, null) == null) throw new IllegalStateException("Missing entry " + entry);
		}
	}

	private void discover(Path out) throws Exception {
		try (var roots = new PrintWriter(Files.newBufferedWriter(out.resolve("roots.tsv")));
			 var vm = new PrintWriter(Files.newBufferedWriter(out.resolve("dispatch.asm")))) {
			roots.println("role\tsite\tentry");
			// Arguments of _initterm_e and _initterm at 542D07 and 542D3C.
			for (int[] range : new int[][]{{0x5cb584, 0x5cb590}, {0x5cabec, 0x5cb580}}) {
				for (int slot = range[0]; slot < range[1]; slot += 4) {
					int va = getInt(toAddr(slot));
					if (va == 0) continue;
					ensure(va);
					roots.printf("init\t%08x\t%08x%n", slot, va);
				}
			}
			// 568060..56806D indexes records of three words and calls the last word.
			for (int slot = 0x5ed908; slot <= 0x5ed974; slot += 12) {
				int va = getInt(toAddr(slot));
				ensure(va);
				roots.printf("table\t%08x\t%08x%n", slot, va);
			}
			// The stores populate a jump table, not a table of independent functions.
			for (var ins = getInstructionAt(toAddr(0x430043)); ins.getAddress().getOffset() <= 0x4303ec; ins = ins.getNext()) {
				if (!ins.getMnemonicString().equals("MOV") || ins.getScalar(1) == null ||
						ins.getScalar(1).getUnsignedValue() < 0x430441) continue;
				int va = (int) ins.getScalar(1).getUnsignedValue();
				disassemble(toAddr(va));
				roots.printf("jump\t%s\t%08x%n", ins.getAddress(), va);
			}
			var listing = currentProgram.getListing();
			for (var ins : listing.getInstructions(toAddr(0x430441), true)) {
				if (ins.getAddress().getOffset() >= 0x433813) break;
				vm.println(ins.getAddress() + "  " + ins);
				if (ins.getFlowType().isCall() && !ins.getFlowType().isComputed())
					roots.printf("jump-call\t%s\t%s%n", ins.getAddress(), ins.getFlows()[0]);
			}
			// In this image only stores intervene between the callback argument and _atexit.
			for (var ref : getReferencesTo(toAddr(0x5425e7))) {
				if (!ref.getReferenceType().isCall()) continue;
				var site = ref.getFromAddress();
				var push = getInstructionBefore(site);
				while (push.getMnemonicString().equals("MOV")) push = push.getPrevious();
				if (!push.getMnemonicString().equals("PUSH") || push.getScalar(0) == null)
					throw new IllegalStateException("Unresolved exit at " + site + ": " + push);
				int va = (int) push.getScalar(0).getUnsignedValue();
				ensure(va);
				roots.printf("exit\t%s\t%08x%n", site, va);
			}
			// Keep address-taken candidates separate from proven call edges. Exclude EH
			// records, library bands, and the intra-function jump targets above.
			var immediates = new TreeMap<Integer, Integer>();
			var scan = listing.getInstructions(true);
			while (scan.hasNext()) {
				var pending = new TreeSet<Integer>();
				for (var ins : scan) {
					String op = ins.getMnemonicString();
					if (!op.equals("MOV") && !op.equals("PUSH") && !op.equals("CALL")) continue;
					int va;
					if (op.equals("CALL")) {
						if (ins.getFlowType().isComputed()) continue;
						va = (int) ins.getFlows()[0].getOffset();
					} else {
						var value = ins.getScalar(op.equals("MOV") ? 1 : 0);
						if (value == null) continue;
						va = (int) value.getUnsignedValue();
						if (va % 16 != 0 || va >= 0x59e000 || va >= 0x4e27f0 && va < 0x5437c0 ||
								va >= 0x430441 && va <= 0x433813 || va < 0x401000) continue;
						immediates.put((int) ins.getAddress().getOffset(), va);
					}
					if (va < 0x401000 || va >= 0x5ca000) continue;
					if (getFunctionAt(toAddr(va)) == null) pending.add(va);
				}
				var added = new AddressSet();
				for (int va : pending) {
					ensure(va);
					added.add(getFunctionAt(toAddr(va)).getBody());
				}
				scan = listing.getInstructions(added, true);
			}
			immediates.forEach((site, va) -> roots.printf("immediate\t%08x\t%08x%n", site, va));
			if (roots.checkError() || vm.checkError()) throw new java.io.IOException("Incomplete root map");
		}
	}

	private void exportSlots(Path out) throws Exception {
		try (var slots = new PrintWriter(Files.newBufferedWriter(out.resolve("slots.tsv")))) {
			slots.println("vftable\towner\toffset\tslot\tentry");
			for (var sym : currentProgram.getSymbolTable().getAllSymbols(true)) {
				if (!sym.getName().equals("vftable") || !sym.getAddress().isMemoryAddress()) continue;
				var table = sym.getAddress();
				int offset = getInt(toAddr(getInt(table.subtract(4)) + 4));
				for (int i = 0; ; ++i) {
					int va = getInt(table.add(i * 4));
					if (va < 0x401000 || va >= 0x5ca000) break;
					slots.printf("%s\t%s\t%d\t%d\t%08x%n", table, sym.getParentNamespace().getName(true), offset, i, va);
				}
			}
			if (slots.checkError()) throw new java.io.IOException("Incomplete vtable map");
		}
	}

	@Override
	protected void run() throws Exception {
		if (!STOCK.equalsIgnoreCase(currentProgram.getExecutableSHA256()) ||
			currentProgram.getImageBase().getOffset() != 0x400000 || currentProgram.getDefaultPointerSize() != 4)
			throw new IllegalArgumentException("Expected unmodified Win32 TADDaemon 61388 at 00400000");
		String[] args = getScriptArgs();
		Path out = Path.of(args[1]);
		Files.createDirectories(out);
		exportSlots(out);
		var names = new HashMap<Integer, String>();
		var match = Pattern.compile("\\{(\\d+), \"([\\w.]+)\"").matcher(Files.readString(Path.of(args[0])));
		while (match.find()) {
			if (names.put(Integer.valueOf(match.group(1)), match.group(2).replace('.', '_')) != null)
				throw new IllegalArgumentException("Duplicate command " + match.group(1));
		}
		// 4677FF references the __cdecl handler RTTI. 47316E copies two IDs, not a connection pointer.
		var txn = new StructureDataType("TADServerTransactionParam32", 8);
		field(txn, 0, WORD, "connectionId");
		field(txn, 4, WORD, "requestId");
		var dynamic = new StructureDataType("JetDynamicBuffer32", 0x18);
		field(dynamic, 0, PTR, "data");
		field(dynamic, 4, WORD, "position");
		field(dynamic, 8, WORD, "capacity");
		field(dynamic, 12, WORD, "length");
		var transaction = new StructureDataType("TADServerTransaction32", 0x44);
		field(transaction, 0, BOOL, "queued");
		field(transaction, 4, WORD, "connectionId");
		field(transaction, 8, WORD, "clientTransactionId");
		field(transaction, 12, WORD, "commandId");
		field(transaction, 0x10, dynamic, "input");
		field(transaction, 0x28, dynamic, "output");
		field(transaction, 0x40, WORD, "startMs");
		var buffer = new StructureDataType("TADBuffer32", 0x1018);
		field(buffer, 0, PTR, "vftable");
		field(buffer, 4, WORD, "unread");
		field(buffer, 8, WORD, "readOffset");
		field(buffer, 12, new ArrayDataType(ByteDataType.dataType, 4096, 1), "cache");
		field(buffer, 0x100c, WORD, "error");
		field(buffer, 0x1010, new PointerDataType(dynamic), "buffer");
		field(buffer, 0x1014, BOOL, "ownsBuffer");
		for (int entry : new int[]{0x4677d0, 0x46b810, 0x46b8a0, 0x472d60, 0x47f6f0, 0x49b240, 0x4a2960, 0x4d0070,
				0x4ee6b0, 0x4ee6c0, 0x4ee6d0}) ensure(entry);
		DataType context = new PointerDataType(txn), stream = new PointerDataType(buffer);
		Set<Integer> handlers = new HashSet<>();
		try (PrintWriter w = new PrintWriter(out.resolve("handlers.tsv").toFile(), "UTF-8")) {
			w.println("id\tregistration\thandler\trole");
			for (var ref : getReferencesTo(toAddr(0x4735a0))) {
				if (!ref.getReferenceType().isCall()) continue;
				var site = ref.getFromAddress();
				var idPush = getInstructionBefore(site);
				// ID 0 uses EDI and an inlined wrapper constructor at 4665BF.
				boolean first = site.getOffset() == 0x4665dd;
				int id = first ? 0 : (int) idPush.getScalar(0).getUnsignedValue();
				var push = first ? getInstructionAt(toAddr(0x4665bf)) : idPush.getPrevious().getPrevious();
				int va = (int) push.getScalar(0).getUnsignedValue();
				ensure(va);
				String role = names.remove(id);
				if (role == null || !handlers.add(va) || !push.getMnemonicString().equals("PUSH"))
					throw new IllegalStateException("Unexpected registration: " + site);
				signature(va, "rpc_" + id + "_" + role, "__cdecl", BOOL,
					arg("transaction", context), arg("request", stream), arg("reply", stream));
				w.printf("%d\t%s\t%08x\t%s%n", id, site, va, role);
			}
			if (!names.isEmpty() || handlers.size() != 148 || w.checkError())
				throw new IllegalStateException("Incomplete command map");
		}
		signature(0x4677d0, "InvokeRpcHandler", "__cdecl", BOOL, arg("handler", PTR),
			arg("transaction", context), arg("request", stream), arg("reply", stream));
		signature(0x46b810, "IndexWriterEntry", "__stdcall", WORD, arg("unused", PTR));
		signature(0x472d60, "ConnectionEntry", "__stdcall", WORD, arg("connection", PTR));
		discover(out);
		DataType transactionPtr = new PointerDataType(transaction);
		signature(0x472fb0, "Transaction_construct", "__thiscall", transactionPtr, arg("inputBytes", WORD));
		signature(0x4720f0, "SendTransactionReply", "__cdecl", BOOL, arg("transaction", transactionPtr));
		name(0x473040, "Transaction_destroy");
		name(0x471c10, "ReadExact");
		name(0x471be0, "WriteExact");
		name(0x473810, "RpcRegistry_find");
		name(0x4741b0, "RpcRegistry_getCallable");
		name(0x57ef00, "TBuffer_construct");
		name(0x57ee80, "TBuffer_destroy");
		var key = new StructureDataType("TADAssetID32", 12);
		field(key, 0, IntegerDataType.dataType, "author");
		field(key, 4, IntegerDataType.dataType, "asset");
		field(key, 8, WORD, "revision");
		DataType idPtr = new PointerDataType(key);
		signature(0x4b6dd0, "ResolveRecordKuid", "__cdecl", idPtr, arg("out", idPtr), arg("key", idPtr));
		signature(0x4b5ad0, "ResolveSecondaryMap", "__cdecl", idPtr, arg("out", idPtr), arg("key", idPtr));
		signature(0x4b5ab0, "ResolvePrimaryMap", "__cdecl", idPtr, arg("out", idPtr), arg("key", idPtr));
		var guard = new StructureDataType("AssetLookupGuard32", 12);
		field(guard, 0, PTR, "db");
		field(guard, 4, PTR, "record");
		field(guard, 8, PTR, "lock");
		DataType guardPtr = new PointerDataType(guard);
		signature(0x44e6f0, "AssetIndex_lookup", "__thiscall", guardPtr,
			arg("out", guardPtr), arg("key", idPtr), arg("lockMode", WORD));
		signature(0x4737b0, "RpcCallable_invoke", "__thiscall", BOOL,
			arg("transaction", context), arg("request", stream), arg("reply", stream));
		signature(0x4730c0, "TADServerTransaction_process", "__thiscall", VoidDataType.dataType);
		var callable = new StructureDataType("RpcCallable32", 12);
		field(callable, 0, PTR, "manager");
		field(callable, 4, PTR, "handler");
		field(callable, 8, PTR, "invoker");
		signature(0x4735a0, "RegisterRpcHandler", "__cdecl", VoidDataType.dataType,
			arg("command", WORD), arg("callback", callable));
		signature(0x44ac20, "AssetIndex_writeStream", "__thiscall", BOOL, arg("stream", PTR));
		signature(0x44b260, "AssetIndex_writeFile", "__thiscall", BOOL, arg("path", PTR));
		signature(0x57ed30, "TBuffer_position", "__thiscall", WORD);
		signature(0x57ed40, "TBuffer_atEnd", "__thiscall", BOOL);
		signature(0x57edb0, "TBuffer_readRaw", "__thiscall", WORD, arg("dest", PTR), arg("count", WORD));
		signature(0x447ea0, "AssetIndex_readState", "__thiscall", WORD);
		name(0x4664e0, "DaemonMain");
		name(0x472540, "TADRPCServerConnection_run");
		name(0x44c640, "AssetIndex_construct");
		name(0x44b9b0, "AssetIndex_destroy");
		name(0x447d60, "MarkIndexDirty");
		name(0x46b560, "PublishIndex");
		name(0x46b970, "ScheduleIndexWrite");
		name(0x46d800, "RecoverIndex");
		name(0x46dbb0, "OpenIndex");
		name(0x475be0, "TADTaskRepairDatabase_slot5");
		name(0x444720, "ResultsLogRemote_construct");
		name(0x4445c0, "ResultsLogRemote_notify");
		name(0x471f10, "SendNotice");
		name(0x4e27f0, "sqlite3_compileoption_get");
		name(0x4ea9e0, "sqlite3_bind_parameter_index");
		signature(0x4ee6b0, "sqlite3_libversion", "__cdecl", new PointerDataType(CharDataType.dataType));
		signature(0x4ee6c0, "sqlite3_sourceid", "__cdecl", new PointerDataType(CharDataType.dataType));
		signature(0x4ee6d0, "sqlite3_libversion_number", "__cdecl", IntegerDataType.dataType);
		name(0x4ee6e0, "sqlite3_threadsafe");
		name(0x50a940, "sqlite3_bind_int64");
		name(0x513250, "sqlite3_column_int");
		name(0x513280, "sqlite3_column_int64");
		name(0x524f10, "sqlite3_close");
		name(0x525cc0, "sqlite3_finalize");
		name(0x525d60, "sqlite3_reset");
		name(0x528180, "sqlite3_prepare_v2");
		name(0x5289a0, "sqlite_openDatabase");
		name(0x531d80, "sqlite3_step");
		name(0x58fa50, "CXSQLiteStatement_step");
		name(0x58fc40, "CXSQLiteStatement_construct");
		name(0x58fab0, "CXSQLiteStatement_acquire");
		name(0x58f980, "CXSQLiteStatement_resetRelease");
		name(0x58f9b0, "CXSQLiteStatement_columnInt64");
		name(0x58fa00, "CXSQLiteStatement_columnInt");
		name(0x58fbc0, "CXSQLiteStatement_bindNamedInt64");
		name(0x58fcd0, "CXSQLite_close");
		name(0x58fe50, "CXSQLite_prepareNamed");
		name(0x590230, "CXSQLite_executeOnce");
		name(0x590320, "CXSQLite_openReadWrite");
		name(0x5906a0, "CXSQLite_recreateReadWrite");
		createLabel(toAddr(0x629170), "g_rpcRegistry", true, SOURCE);
		name(0x476c20, "ValidateAsset");
		signature(0x4765b0, "RunValidator", "__cdecl", BOOL, arg("pstringValue", WORD),
			arg("path", PTR), arg("results", PTR));
		name(0x474780, "ReplaceDependencies");
		name(0x474af0, "ReadForwardDependencies");
		name(0x474cb0, "ReadReverseDependencies");
		name(0x474e70, "ReadDependencyRange");
		name(0x4751f0, "OpenDependencyStore");
		try (PrintWriter entries = new PrintWriter(out.resolve("candidates.txt").toFile(), "UTF-8");
			 PrintWriter types = new PrintWriter(out.resolve("types.tsv").toFile(), "UTF-8")) {
			types.println("entry\tname\tprototype");
			for (Function f : currentProgram.getFunctionManager().getFunctions(true)) {
				if (f.isThunk() || f.isExternal()) continue;
				if (f.getSymbol().getSource() == SOURCE)
					types.printf("%s\t%s\t%s%n", f.getEntryPoint(), f.getName(),
						f.getSignatureSource() == SOURCE ? f.getPrototypeString(false, true) : "");
				long va = f.getEntryPoint().getOffset();
				if (va >= 0x4e27f0 && va < 0x5437c0) continue;
				if (!f.getName().matches("^(Unwind|Catch|Catch_All)@.*")) entries.println(f.getEntryPoint());
			}
			if (entries.checkError() || types.checkError()) throw new java.io.IOException("Incomplete FP0 tables");
		}
		createLabel(toAddr(0x628d00), "g_assetIndex", true, SOURCE);
		createLabel(toAddr(0x628d30), "g_assetIndexLock", true, SOURCE);
		createLabel(toAddr(0x628d3c), "g_assetIndexLockDepth", true, SOURCE);
		createLabel(toAddr(0x629090), "g_dirtyMask", true, SOURCE);
		createLabel(toAddr(0x62331c), "g_lastWriteTime", true, SOURCE);
		createLabel(toAddr(0x628c38), "g_lastIndexActivity", true, SOURCE);
		println("FP0: typed " + handlers.size() + " RPC handlers");
	}
}
