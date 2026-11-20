// Deterministic function inventory and call-graph export for a Ghidra program.
//
// Usage (headless):
//   analyzeHeadless <projectDir> <projectName> -process <file> -noanalysis \
//     -scriptPath analysis/ghidra \
//     -postScript ExportFunctionInventory.java <outDir> <sourceRevision>
//
// The script writes only addresses, sizes, symbol metadata and reference
// relationships. It never writes original instruction bytes or decompiled
// text, so the output is safe to track. All collections are emitted in a
// stable address/name order; running the export twice on the same analyzed
// program produces byte-identical files.
//
// Schema version 1.0.0.

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;
import java.util.ArrayList;
import java.util.Collections;
import java.util.Comparator;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;
import java.util.TreeSet;

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.address.AddressSet;
import ghidra.program.model.address.AddressSetView;
import ghidra.program.model.symbol.FlowType;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.CodeUnit;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionIterator;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.listing.Instruction;
import ghidra.program.model.listing.InstructionIterator;
import ghidra.program.model.listing.Listing;
import ghidra.program.model.listing.Program;
import ghidra.program.model.mem.Memory;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.Namespace;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.ReferenceIterator;
import ghidra.program.model.symbol.ReferenceManager;
import ghidra.program.model.symbol.SourceType;
import ghidra.program.model.symbol.Symbol;
import ghidra.program.model.symbol.SymbolIterator;
import ghidra.program.model.symbol.SymbolType;
import ghidra.framework.Application;
import ghidra.framework.HeadlessGhidraApplicationConfiguration;

public class ExportFunctionInventory extends GhidraScript {

    private static final String SCHEMA_VERSION = "1.0.0";
    private static final String EXPORTER_NAME = "ExportFunctionInventory.java";
    private static final String EXPORTER_VERSION = "1.0.0";

    private final Map<String, String> edgeKinds = new HashMap<>();

    private Program program;
    private long imageBase;
    private long execUndefined;
    private long execCodeOutside;
    private long execDataOutside;
    private long execPadding;

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 1) {
            printerr("usage: ExportFunctionInventory.java <outDir> [sourceRevision]");
            return;
        }
        String outDirPath = args[0];
        String sourceRevision = args.length > 1 ? args[1] : "unknown";
        File outDir = new File(outDirPath);
        if (!outDir.exists() && !outDir.mkdirs()) {
            printerr("cannot create output directory: " + outDirPath);
            return;
        }

        program = currentProgram;
        imageBase = program.getImageBase().getOffset();

        Memory memory = program.getMemory();
        Listing listing = program.getListing();
        ReferenceManager refMan = program.getReferenceManager();

        String sha256 = program.getExecutableSHA256();
        if (sha256 == null || sha256.isEmpty()) {
            sha256 = sha256OfFile(program.getExecutablePath());
        }

        // ---- functions -------------------------------------------------
        List<Function> functions = new ArrayList<>();
        FunctionIterator fit = program.getFunctionManager().getFunctions(true);
        while (fit.hasNext()) {
            functions.add(fit.next());
        }
        // getFunctions(forward) omits the EXTERNAL block entries; external
        // imports are recognized functions too and belong in the inventory.
        FunctionIterator efit = program.getFunctionManager().getExternalFunctions();
        while (efit.hasNext()) {
            functions.add(efit.next());
        }
        Collections.sort(functions, new Comparator<Function>() {
            @Override
            public int compare(Function a, Function b) {
                if (a.isExternal() != b.isExternal()) {
                    return a.isExternal() ? 1 : -1;
                }
                return a.getEntryPoint().compareTo(b.getEntryPoint());
            }
        });

        Map<Address, Function> byEntry = new HashMap<>();
        AddressSet bodyUnion = new AddressSet();
        for (Function f : functions) {
            byEntry.put(f.getEntryPoint(), f);
            bodyUnion = bodyUnion.union(f.getBody());
        }

        // ---- call graph ------------------------------------------------
        // caller entry -> callee entry -> list of call-site VAs
        Map<Address, Map<Address, TreeSet<Long>>> edges = new TreeMap<>();
        List<String> unresolved = new ArrayList<>();
        TreeMap<Long, int[]> callTargetsWithoutFunction = new TreeMap<>();

        FunctionManager functionManager = program.getFunctionManager();

        for (Function f : functions) {
            if (f.isExternal() || f.isThunk()) {
                continue;
            }
            InstructionIterator iit = listing.getInstructions(f.getBody(), true);
            while (iit.hasNext()) {
                Instruction ins = iit.next();
                FlowType ft = ins.getFlowType();
                boolean isCall = ft.isCall();
                boolean isTailJump = ft.isJump()
                        && "JMP".equalsIgnoreCase(ins.getMnemonicString());
                if (!isCall && !isTailJump) {
                    continue;
                }
                Address[] flows = ins.getFlows();
                Function target = null;
                boolean interior = false;
                Address targetAddress = null;
                if (flows.length == 1) {
                    targetAddress = flows[0];
                    target = functionManager.getFunctionAt(targetAddress);
                }
                if (target == null) {
                    // Calls through an import pointer (`call dword ptr [IAT]`)
                    // have no computed flow, but Ghidra records a reference to
                    // the external function symbol. Treat that as resolved.
                    for (Reference r : ins.getReferencesFrom()) {
                        if (!r.getReferenceType().isCall()
                                && !r.getReferenceType().isJump()) {
                            continue;
                        }
                        Function refTarget =
                                functionManager.getFunctionAt(r.getToAddress());
                        if (refTarget != null) {
                            target = refTarget;
                            targetAddress = r.getToAddress();
                            break;
                        }
                    }
                }
                if (target == null && targetAddress != null) {
                    // Shared code inside an existing function (compiler
                    // shared-return blocks, merged bodies): attribute the
                    // transfer to the containing function.
                    Function container =
                            functionManager.getFunctionContaining(targetAddress);
                    if (container != null && !container.equals(f)) {
                        target = container;
                        interior = true;
                    }
                }
                if (target != null) {
                    String kind = isCall
                            ? (interior ? "call_interior" : "call")
                            : (interior ? "tail_call_interior" : "tail_call");
                    addEdge(edges, f.getEntryPoint(), target.getEntryPoint(),
                            ins.getAddress(), kind);
                }
                else {
                    if (ft.isComputed() || flows.length > 1) {
                        unresolved.add(unresolvedJson(f, ins, flows));
                    }
                    else if (flows.length == 0) {
                        unresolved.add(unresolvedJson(f, ins, flows));
                    }
                    else {
                        // Direct control transfer to an address that Ghidra did
                        // not recognize as a function entry.
                        Address dest = flows[0];
                        Long key = Long.valueOf(dest.getOffset());
                        int[] n = callTargetsWithoutFunction.get(key);
                        if (n == null) {
                            n = new int[] { 0, 0 };
                            callTargetsWithoutFunction.put(key, n);
                        }
                        if (isCall) {
                            n[0]++;
                        }
                        else {
                            n[1]++;
                        }
                    }
                }
            }
        }
        // Thunk relationships (thunk entry -> thunked target).
        for (Function f : functions) {
            if (!f.isThunk()) {
                continue;
            }
            Function target = f.getThunkedFunction(true);
            if (target != null) {
                addEdge(edges, f.getEntryPoint(), target.getEntryPoint(),
                        f.getEntryPoint(), "thunk");
            }
        }

        // ---- imports / external symbols --------------------------------
        List<String> externalSymbols = new ArrayList<>();
        SymbolIterator sit = program.getSymbolTable().getExternalSymbols();
        while (sit.hasNext()) {
            Symbol s = sit.next();
            externalSymbols.add(symbolJson(s));
        }
        Collections.sort(externalSymbols);

        // ---- gaps in executable regions --------------------------------
        List<String> blocksJson = new ArrayList<>();
        List<String> gapsJson = new ArrayList<>();
        long execBytes = 0;
        long execCovered = 0;
        execUndefined = 0;
        execCodeOutside = 0;
        execDataOutside = 0;
        execPadding = 0;
        List<MemoryBlock> blocks = new ArrayList<>();
        for (MemoryBlock b : memory.getBlocks()) {
            blocks.add(b);
        }
        Collections.sort(blocks, new Comparator<MemoryBlock>() {
            @Override
            public int compare(MemoryBlock a, MemoryBlock b) {
                return a.getStart().compareTo(b.getStart());
            }
        });
        for (MemoryBlock b : blocks) {
            long size = b.getEnd().getOffset() - b.getStart().getOffset() + 1;
            blocksJson.add(blockJson(b, size));
            if (!b.isExecute() || !b.isInitialized() || b.isExternalBlock()) {
                continue;
            }
            execBytes += size;
            AddressSet blockSet = new AddressSet(b.getStart(), b.getEnd());
            AddressSet uncovered = blockSet.subtract(bodyUnion);
            execCovered += (size - uncovered.getNumAddresses());

            // Walk uncovered ranges and coalesce equal-kind runs.
            for (ghidra.program.model.address.AddressRange range
                    : uncovered.getAddressRanges()) {
                GapRun current = null;
                Address a = range.getMinAddress();
                Address end = range.getMaxAddress();
                while (a != null && end != null && a.compareTo(end) <= 0) {
                    CodeUnit cu = listing.getCodeUnitAt(a);
                    String kind;
                    long len;
                    Instruction ins = null;
                    if (cu == null) {
                        kind = "undefined";
                        len = 1;
                    }
                    else if (cu instanceof Instruction) {
                        kind = "code_outside_function";
                        ins = (Instruction) cu;
                        len = cu.getLength();
                    }
                    else if (cu instanceof Data) {
                        kind = "data_outside_function";
                        len = cu.getLength();
                    }
                    else {
                        kind = "other";
                        len = cu.getLength();
                    }
                    long remaining = end.getOffset() - a.getOffset() + 1;
                    if (len > remaining) {
                        len = remaining;
                    }
                    if (current != null && current.kind.equals(kind)
                            && current.endExclusive == a.getOffset()) {
                        current.endExclusive = a.getOffset() + len;
                        current.units++;
                    }
                    else {
                        if (current != null) {
                            gapsJson.add(current.json());
                            tally(current.kind, current);
                        }
                        current = new GapRun(b.getName(), kind, a.getOffset(),
                                a.getOffset() + len, ins);
                    }
                    if (ins != null) {
                        current.firstMnemonic = ins.getMnemonicString();
                        if (current.instructionCount == 0) {
                            current.firstInstruction = shorten(ins.toString(), 96);
                        }
                        current.instructionCount++;
                    }
                    a = a.add(len);
                }
                if (current != null) {
                    gapsJson.add(current.json());
                    tally(current.kind, current);
                }
            }
        }
        Collections.sort(gapsJson);

        List<String> missingTargets = new ArrayList<>();
        for (Map.Entry<Long, int[]> e : callTargetsWithoutFunction.entrySet()) {
            long va = e.getKey().longValue();
            int[] counts = e.getValue();
            missingTargets.add("{ \"va\": \"" + hex(va) + "\", \"rva\": \""
                    + hex(va - imageBase) + "\", \"call_references\": "
                    + counts[0] + ", \"jump_references\": " + counts[1] + " }");
        }

        Collections.sort(unresolved);

        // ---- emit -------------------------------------------------------
        writeJson(outDir, "functions.json", functionsJson(functions, byEntry, refMan, edges));
        writeJson(outDir, "callgraph.json", callgraphJson(edges, edgeKinds));
        writeJson(outDir, "imports.json", arrayDoc("imports", externalSymbols));
        writeJson(outDir, "gaps.json", gapsDoc(blocksJson, gapsJson, missingTargets,
                execBytes, execCovered, execUndefined, execCodeOutside,
                execDataOutside, execPadding));
        writeJson(outDir, "unresolved_indirect.json",
                arrayDoc("unresolved_indirect_control_flow", unresolved));
        writeJson(outDir, "metadata.json", metadataJson(sha256, sourceRevision,
                functions, execBytes, execCovered, externalSymbols.size(),
                program.getFunctionManager().getFunctionCount()));
        println("exported " + functions.size() + " functions, "
                + countEdges(edges) + " call-graph edges, "
                + unresolved.size() + " unresolved indirect transfers");
    }

    // ------------------------------------------------------------------
    // JSON builders
    // ------------------------------------------------------------------

    private String metadataJson(String sha256, String sourceRevision,
            List<Function> functions, long execBytes, long execCovered,
            int externalSymbolCount, int functionManagerCount) {
        int internal = 0;
        int external = 0;
        int thunks = 0;
        for (Function f : functions) {
            if (f.isExternal()) {
                external++;
            }
            else {
                internal++;
            }
            if (f.isThunk()) {
                thunks++;
            }
        }
        StringBuilder sb = new StringBuilder();
        sb.append("{\n");
        sb.append(" \"schema_version\": \"").append(SCHEMA_VERSION).append("\",\n");
        sb.append(" \"exporter\": { \"name\": \"").append(EXPORTER_NAME)
                .append("\", \"version\": \"").append(EXPORTER_VERSION).append("\" },\n");
        sb.append(" \"program\": {\n");
        sb.append("  \"file_name\": ").append(q(new File(program.getExecutablePath()).getName())).append(",\n");
        sb.append("  \"sha256\": ").append(q(sha256)).append(",\n");
        sb.append("  \"md5\": ").append(q(nz(program.getExecutableMD5()))).append(",\n");
        sb.append("  \"format\": ").append(q(nz(program.getExecutableFormat()))).append(",\n");
        sb.append("  \"language_id\": ").append(q(program.getLanguageID().getIdAsString())).append(",\n");
        sb.append("  \"compiler_spec_id\": ").append(q(program.getCompilerSpec().getCompilerSpecID().getIdAsString())).append(",\n");
        sb.append("  \"compiler\": ").append(q(nz(program.getCompiler()))).append(",\n");
        sb.append("  \"image_base\": ").append(q(hex(imageBase))).append(",\n");
        sb.append("  \"min_address\": ").append(q(hex(program.getMinAddress().getOffset()))).append(",\n");
        sb.append("  \"max_address\": ").append(q(hex(program.getMaxAddress().getOffset()))).append("\n");
        sb.append(" },\n");
        sb.append(" \"ghidra\": {\n");
        sb.append("  \"version\": ").append(q(nz(Application.getApplicationVersion()))).append(",\n");
        sb.append("  \"release_name\": ").append(q(nz(Application.getApplicationReleaseName()))).append(",\n");
        sb.append("  \"build_date\": ").append(q(nz(Application.getBuildDate()))).append("\n");
        sb.append(" },\n");
        sb.append(" \"analysis\": {\n");
        sb.append("  \"mode\": \"headless-import-default-analyzers\",\n");
        sb.append("  \"analysis_timeout_per_file_seconds\": 900,\n");
        sb.append("  \"source_revision\": ").append(q(sourceRevision)).append("\n");
        sb.append(" },\n");
        sb.append(" \"counts\": {\n");
        sb.append("  \"function_manager_count\": ").append(functionManagerCount).append(",\n");
        sb.append("  \"functions_total\": ").append(functions.size()).append(",\n");
        sb.append("  \"functions_internal\": ").append(internal).append(",\n");
        sb.append("  \"functions_external\": ").append(external).append(",\n");
        sb.append("  \"functions_thunk\": ").append(thunks).append(",\n");
        sb.append("  \"external_symbols\": ").append(externalSymbolCount).append(",\n");
        sb.append("  \"executable_bytes\": ").append(execBytes).append(",\n");
        sb.append("  \"executable_bytes_in_function_bodies\": ").append(execCovered).append(",\n");
        sb.append("  \"executable_bytes_not_in_function_bodies\": ").append(execBytes - execCovered).append("\n");
        sb.append(" }\n");
        sb.append("}\n");
        return sb.toString();
    }

    private String functionsJson(List<Function> functions,
            Map<Address, Function> byEntry, ReferenceManager refMan,
            Map<Address, Map<Address, TreeSet<Long>>> edges) {
        StringBuilder sb = new StringBuilder();
        sb.append("{\n \"schema_version\": \"").append(SCHEMA_VERSION).append("\",\n");
        sb.append(" \"functions\": [\n");
        for (int i = 0; i < functions.size(); i++) {
            Function f = functions.get(i);
            Address entry = f.getEntryPoint();
            sb.append("  ").append(functionJson(f, refMan, edges));
            if (i + 1 < functions.size()) {
                sb.append(",");
            }
            sb.append("\n");
        }
        sb.append(" ]\n}\n");
        return sb.toString();
    }

    private String functionJson(Function f, ReferenceManager refMan,
            Map<Address, Map<Address, TreeSet<Long>>> edges) {
        Address entry = f.getEntryPoint();
        long va = entry.getOffset();
        long rva = va - imageBase;
        boolean external = f.isExternal();
        String id = (external ? "ext_" : "fn_") + String.format("%08x", va & 0xffffffffL);

        Symbol symbol = f.getSymbol();
        Namespace ns = f.getParentNamespace();
        String nsName = ns == null ? "" : ns.getName(true);
        String name = f.getName();
        String qualified = name;
        if (nsName != null && !nsName.isEmpty() && !nsName.equals("Global")) {
            qualified = nsName + "::" + name;
        }

        long bodySize = f.getBody().getNumAddresses();
        Address bodyMin = f.getBody().getMinAddress();
        Address bodyMax = f.getBody().getMaxAddress();
        long extentSize = (bodyMin == null)
                ? 0
                : bodyMax.getOffset() - bodyMin.getOffset() + 1;

        StringBuilder ranges = new StringBuilder("[");
        AddressSetView body = f.getBody();
        AddressRangeIteratorWrapper rit = new AddressRangeIteratorWrapper(
                body.getAddressRanges());
        boolean firstRange = true;
        while (rit.hasNext()) {
            long[] r = rit.next();
            if (!firstRange) {
                ranges.append(", ");
            }
            ranges.append("[\"").append(hex(r[0])).append("\", \"")
                    .append(hex(r[1])).append("\"]");
            firstRange = false;
        }
        ranges.append("]");

        MemoryBlock block = program.getMemory().getBlock(entry);
        String section = external ? "EXTERNAL" : (block == null ? "" : block.getName());
        List<String> bodyBlocks = new ArrayList<>();
        if (bodyMin != null) {
            for (MemoryBlock b : program.getMemory().getBlocks()) {
                if (b.getStart().compareTo(bodyMax) <= 0
                        && b.getEnd().compareTo(bodyMin) >= 0) {
                    bodyBlocks.add(b.getName());
                }
            }
        }

        // Incoming references.
        int inCode = 0;
        int inData = 0;
        int inOther = 0;
        TreeSet<String> callerSet = new TreeSet<>();
        ReferenceIterator rit2 = refMan.getReferencesTo(entry);
        while (rit2.hasNext()) {
            Reference r = rit2.next();
            if (r.getReferenceType().isCall() || r.getReferenceType().isJump()) {
                inCode++;
                Function from = program.getFunctionManager()
                        .getFunctionContaining(r.getFromAddress());
                callerSet.add("{\"from\": " + q(hex(r.getFromAddress().getOffset()))
                        + ", \"site\": " + q(hex(r.getFromAddress().getOffset()))
                        + ", \"kind\": " + q(r.getReferenceType().getName())
                        + ", \"from_function\": "
                        + q(from == null ? "" : hex(from.getEntryPoint().getOffset()))
                        + "}");
            }
            else if (r.getReferenceType().isData()) {
                inData++;
            }
            else {
                inOther++;
            }
        }

        // Outgoing references (any reference whose source is inside the body).
        int outCode = 0;
        int outData = 0;
        int outOther = 0;
        if (bodyMin != null) {
            InstructionIterator iit = program.getListing().getInstructions(body, true);
            while (iit.hasNext()) {
                Instruction ins = iit.next();
                Reference[] refs = ins.getReferencesFrom();
                for (Reference r : refs) {
                    if (r.getReferenceType().isCall() || r.getReferenceType().isJump()) {
                        outCode++;
                    }
                    else if (r.getReferenceType().isData()) {
                        outData++;
                    }
                    else {
                        outOther++;
                    }
                }
            }
        }

        StringBuilder sb = new StringBuilder();
        sb.append("{");
        sb.append("\"id\": ").append(q(id)).append(", ");
        sb.append("\"entry_va\": ").append(q(hex(va))).append(", ");
        if (external) {
            sb.append("\"entry_rva\": null, ");
            sb.append("\"external_ordinal\": ").append(va).append(", ");
        }
        else {
            sb.append("\"entry_rva\": ").append(q(hex(rva))).append(", ");
        }
        sb.append("\"name\": ").append(q(name)).append(", ");
        sb.append("\"namespace\": ").append(q(nsName)).append(", ");
        sb.append("\"qualified_name\": ").append(q(qualified)).append(", ");
        sb.append("\"symbol_type\": ").append(q(symbol == null
                ? "NONE" : symbol.getSymbolType().toString())).append(", ");
        sb.append("\"symbol_source\": ").append(q(symbol == null
                ? "NONE" : sourceName(symbol.getSource()))).append(", ");
        sb.append("\"signature_source\": ").append(q(sourceName(f.getSignatureSource()))).append(", ");
        sb.append("\"is_external\": ").append(external).append(", ");
        sb.append("\"is_thunk\": ").append(f.isThunk()).append(", ");
        sb.append("\"thunk_target_va\": ").append(q(thunkTarget(f))).append(", ");
        sb.append("\"is_inline\": ").append(f.isInline()).append(", ");
        sb.append("\"is_noreturn\": ").append(f.hasNoReturn()).append(", ");
        sb.append("\"has_varargs\": ").append(f.hasVarArgs()).append(", ");
        sb.append("\"parameter_count\": ").append(f.getParameterCount()).append(", ");
        sb.append("\"stack_frame_size\": ").append(f.getStackFrame() == null
                ? 0 : f.getStackFrame().getFrameSize()).append(", ");
        sb.append("\"calling_convention\": ").append(q(nz(f.getCallingConventionName()))).append(", ");
        sb.append("\"section\": ").append(q(section)).append(", ");
        sb.append("\"body_blocks\": [");
        for (int i = 0; i < bodyBlocks.size(); i++) {
            if (i > 0) {
                sb.append(", ");
            }
            sb.append(q(bodyBlocks.get(i)));
        }
        sb.append("], ");
        sb.append("\"body_size\": ").append(bodySize).append(", ");
        sb.append("\"extent_min_va\": ").append(q(bodyMin == null ? "" : hex(bodyMin.getOffset())));
        sb.append(", \"extent_max_va\": ").append(q(bodyMax == null ? "" : hex(bodyMax.getOffset())));
        sb.append(", \"extent_size\": ").append(extentSize).append(", ");
        sb.append("\"body_ranges\": ").append(ranges).append(", ");
        sb.append("\"incoming_refs\": {\"code\": ").append(inCode)
                .append(", \"data\": ").append(inData)
                .append(", \"other\": ").append(inOther).append("}, ");
        sb.append("\"outgoing_refs\": {\"code\": ").append(outCode)
                .append(", \"data\": ").append(outData)
                .append(", \"other\": ").append(outOther).append("}, ");
        sb.append("\"callers\": [");
        int ci = 0;
        for (String c : callerSet) {
            if (ci > 0) {
                sb.append(", ");
            }
            sb.append(c);
            ci++;
        }
        sb.append("], ");
        sb.append("\"callees\": [");
        Map<Address, TreeSet<Long>> calleeMap = edges.get(entry);
        if (calleeMap != null) {
            int ei = 0;
            for (Map.Entry<Address, TreeSet<Long>> ce : calleeMap.entrySet()) {
                if (ei > 0) {
                    sb.append(", ");
                }
                sb.append("{\"va\": ").append(q(hex(ce.getKey().getOffset())))
                        .append(", \"kind\": ")
                        .append(q(edgeKinds.get(edgeKey(entry, ce.getKey())) == null
                                ? "call"
                                : edgeKinds.get(edgeKey(entry, ce.getKey()))))
                        .append(", \"sites\": [");
                int si = 0;
                for (Long site : ce.getValue()) {
                    if (si > 0) {
                        sb.append(", ");
                    }
                    sb.append(q(hex(site.longValue())));
                    si++;
                }
                sb.append("]}");
                ei++;
            }
        }
        sb.append("]}");
        return sb.toString();
    }

    private String thunkTarget(Function f) {
        if (!f.isThunk()) {
            return "";
        }
        Function t = f.getThunkedFunction(true);
        return t == null ? "" : hex(t.getEntryPoint().getOffset());
    }

    private String symbolJson(Symbol s) {
        Namespace ns = s.getParentNamespace();
        return "{ \"name\": " + q(s.getName())
                + ", \"library\": " + q(ns == null ? "" : ns.getName(true))
                + ", \"entry_va\": " + q(hex(s.getAddress().getOffset()))
                + ", \"ordinal\": " + s.getAddress().getOffset()
                + ", \"symbol_type\": " + q(s.getSymbolType().toString())
                + ", \"symbol_source\": " + q(sourceName(s.getSource()))
                + " }";
    }

    private String blockJson(MemoryBlock b, long size) {
        StringBuilder sb = new StringBuilder();
        sb.append("{ \"name\": ").append(q(b.getName()))
                .append(", \"start_va\": ").append(q(hex(b.getStart().getOffset())))
                .append(", \"end_va\": ").append(q(hex(b.getEnd().getOffset())))
                .append(", \"size\": ").append(size)
                .append(", \"read\": ").append(b.isRead())
                .append(", \"write\": ").append(b.isWrite())
                .append(", \"initialized\": ").append(b.isInitialized())
                .append(", \"executable\": ").append(b.isExecute())
                .append(", \"external\": ").append(b.isExternalBlock())
                .append(", \"type\": ").append(q(b.getType().toString()))
                .append(" }");
        return sb.toString();
    }

    private String gapsDoc(List<String> blocks, List<String> gaps,
            List<String> missingTargets, long execBytes, long execCovered,
            long execUndefined, long execCodeOutside, long execDataOutside,
            long execPadding) {
        StringBuilder sb = new StringBuilder();
        sb.append("{\n \"schema_version\": \"").append(SCHEMA_VERSION).append("\",\n");
        sb.append(" \"summary\": {");
        sb.append("\"executable_bytes\": ").append(execBytes);
        sb.append(", \"executable_bytes_in_function_bodies\": ").append(execCovered);
        sb.append(", \"executable_bytes_not_in_function_bodies\": ").append(execBytes - execCovered);
        sb.append(", \"undefined_bytes_outside_bodies\": ").append(execUndefined);
        sb.append(", \"code_bytes_outside_bodies\": ").append(execCodeOutside);
        sb.append(", \"data_bytes_outside_bodies\": ").append(execDataOutside);
        sb.append("},\n \"memory_blocks\": [\n  ");
        appendList(sb, blocks);
        sb.append(" ],\n \"unrecognized_ranges\": [\n  ");
        appendList(sb, gaps);
        sb.append(" ],\n \"direct_branch_targets_without_function\": [\n  ");
        appendList(sb, missingTargets);
        sb.append(" ]\n}\n");
        return sb.toString();
    }

    private void appendList(StringBuilder sb, List<String> items) {
        for (int i = 0; i < items.size(); i++) {
            if (i > 0) {
                sb.append(",\n  ");
            }
            sb.append(items.get(i));
        }
    }

    private String callgraphJson(Map<Address, Map<Address, TreeSet<Long>>> edges,
            Map<String, String> kinds) {
        StringBuilder sb = new StringBuilder();
        sb.append("{\n \"schema_version\": \"").append(SCHEMA_VERSION).append("\",\n");
        sb.append(" \"edges\": [\n");
        boolean first = true;
        for (Map.Entry<Address, Map<Address, TreeSet<Long>>> ce : edges.entrySet()) {
            for (Map.Entry<Address, TreeSet<Long>> te : ce.getValue().entrySet()) {
                String kind = kinds.get(edgeKey(ce.getKey(), te.getKey()));
                if (!first) {
                    sb.append(",\n");
                }
                first = false;
                sb.append("  { \"caller_va\": ").append(q(hex(ce.getKey().getOffset())))
                        .append(", \"callee_va\": ").append(q(hex(te.getKey().getOffset())))
                        .append(", \"kind\": ").append(q(kind == null ? "call" : kind))
                        .append(", \"sites\": [");
                int i = 0;
                for (Long site : te.getValue()) {
                    if (i > 0) {
                        sb.append(", ");
                    }
                    sb.append(q(hex(site.longValue())));
                    i++;
                }
                sb.append("] }");
            }
        }
        sb.append("\n ]\n}\n");
        return sb.toString();
    }

    private String unresolvedJson(Function f, Instruction ins, Address[] flows) {
        StringBuilder targets = new StringBuilder();
        for (int i = 0; i < flows.length && i < 8; i++) {
            if (i > 0) {
                targets.append(", ");
            }
            targets.append(q(hex(flows[i].getOffset())));
        }
        String operand = "";
        int n = ins.getNumOperands();
        for (int i = 0; i < n; i++) {
            if (i > 0) {
                operand += ", ";
            }
            operand += ins.getDefaultOperandRepresentation(i);
        }
        return "{ \"function_va\": " + q(hex(f.getEntryPoint().getOffset()))
                + ", \"site_va\": " + q(hex(ins.getAddress().getOffset()))
                + ", \"mnemonic\": " + q(ins.getMnemonicString())
                + ", \"flow_type\": " + q(ins.getFlowType().getName())
                + ", \"operand\": " + q(shorten(operand, 96))
                + ", \"resolved_targets\": [" + targets + "] }";
    }

    private void addEdge(Map<Address, Map<Address, TreeSet<Long>>> edges,
            Address caller, Address callee, Address site, String kind) {
        Map<Address, TreeSet<Long>> m = edges.get(caller);
        if (m == null) {
            m = new TreeMap<>();
            edges.put(caller, m);
        }
        TreeSet<Long> sites = m.get(callee);
        if (sites == null) {
            sites = new TreeSet<>();
            m.put(callee, sites);
        }
        sites.add(Long.valueOf(site.getOffset()));
        String key = edgeKey(caller, callee);
        String old = edgeKinds.get(key);
        if (old == null || kindRank(kind) > kindRank(old)) {
            edgeKinds.put(key, kind);
        }
    }

    private int kindRank(String kind) {
        if ("call".equals(kind)) {
            return 4;
        }
        if ("tail_call".equals(kind)) {
            return 3;
        }
        if ("call_interior".equals(kind)) {
            return 2;
        }
        if ("tail_call_interior".equals(kind)) {
            return 1;
        }
        return 0;
    }

    private String edgeKey(Address a, Address b) {
        return a.toString() + "->" + b.toString();
    }

    private int countEdges(Map<Address, Map<Address, TreeSet<Long>>> edges) {
        int n = 0;
        for (Map<Address, TreeSet<Long>> m : edges.values()) {
            n += m.size();
        }
        return n;
    }

    private String arrayDoc(String name, List<String> records) {
        StringBuilder sb = new StringBuilder();
        sb.append("{\n \"schema_version\": \"").append(SCHEMA_VERSION).append("\",\n");
        sb.append(" \"").append(name).append("\": [\n  ");
        appendList(sb, records);
        sb.append(" ]\n}\n");
        return sb.toString();
    }

    // ------------------------------------------------------------------
    // Helpers
    // ------------------------------------------------------------------

    private void tally(String kind, GapRun r) {
        long n = r.endExclusive - r.start;
        if ("undefined".equals(kind)) {
            execUndefined += n;
        }
        else if ("code_outside_function".equals(kind)) {
            execCodeOutside += n;
        }
        else if ("data_outside_function".equals(kind)) {
            execDataOutside += n;
        }
        else {
            execPadding += n;
        }
    }

    private final class GapRun {
        final String block;
        final String kind;
        final long start;
        long endExclusive;
        int units;
        int instructionCount;
        String firstInstruction = "";
        String firstMnemonic = "";

        GapRun(String block, String kind, long start, long endExclusive,
                Instruction ins) {
            this.block = block;
            this.kind = kind;
            this.start = start;
            this.endExclusive = endExclusive;
            this.units = 1;
            if (ins != null) {
                this.firstMnemonic = ins.getMnemonicString();
            }
        }

        String json() {
            StringBuilder sb = new StringBuilder();
            sb.append("{ \"block\": ").append(q(block))
                    .append(", \"kind\": ").append(q(kind))
                    .append(", \"start_va\": ").append(q(hex(start)))
                    .append(", \"end_va\": ").append(q(hex(endExclusive - 1)))
                    .append(", \"size\": ").append(endExclusive - start)
                    .append(", \"code_units\": ").append(units);
            if ("code_outside_function".equals(kind)) {
                sb.append(", \"instruction_count\": ").append(instructionCount)
                        .append(", \"first_instruction\": ").append(q(firstInstruction));
            }
            sb.append(" }");
            return sb.toString();
        }
    }

    private static final class AddressRangeIteratorWrapper {
        private final java.util.Iterator<ghidra.program.model.address.AddressRange> it;

        AddressRangeIteratorWrapper(
                java.util.Iterator<ghidra.program.model.address.AddressRange> it) {
            this.it = it;
        }

        boolean hasNext() {
            return it.hasNext();
        }

        long[] next() {
            ghidra.program.model.address.AddressRange r = it.next();
            return new long[] { r.getMinAddress().getOffset(),
                    r.getMaxAddress().getOffset() };
        }
    }

    private String sourceName(SourceType s) {
        return s == null ? "NONE" : s.toString();
    }

    private String nz(String s) {
        return s == null ? "" : s;
    }

    private String q(String s) {
        return "\"" + esc(s) + "\"";
    }

    private String esc(String s) {
        if (s == null) {
            return "";
        }
        StringBuilder sb = new StringBuilder(s.length() + 8);
        for (int i = 0; i < s.length(); i++) {
            char c = s.charAt(i);
            switch (c) {
                case '\\': sb.append("\\\\"); break;
                case '"': sb.append("\\\""); break;
                case '\n': sb.append("\\n"); break;
                case '\r': sb.append("\\r"); break;
                case '\t': sb.append("\\t"); break;
                default:
                    if (c < 0x20) {
                        sb.append(String.format("\\u%04x", (int) c));
                    }
                    else {
                        sb.append(c);
                    }
            }
        }
        return sb.toString();
    }

    private String shorten(String s, int max) {
        String t = s.replace('\n', ' ').replace('\r', ' ');
        return t.length() <= max ? t : t.substring(0, max);
    }

    private String hex(long v) {
        if (v < 0) {
            return String.format("0x%08x", v & 0xffffffffL);
        }
        return String.format("0x%08x", v);
    }

    private void writeJson(File dir, String name, String content)
            throws IOException {
        File f = new File(dir, name);
        try (Writer w = new OutputStreamWriter(
                new FileOutputStream(f), StandardCharsets.UTF_8)) {
            w.write(content);
        }
    }

    private String sha256OfFile(String path) {
        if (path == null) {
            return "";
        }
        try {
            MessageDigest md = MessageDigest.getInstance("SHA-256");
            byte[] buf = new byte[1 << 20];
            try (java.io.InputStream in = new java.io.FileInputStream(path)) {
                int n;
                while ((n = in.read(buf)) > 0) {
                    md.update(buf, 0, n);
                }
            }
            StringBuilder sb = new StringBuilder();
            for (byte b : md.digest()) {
                sb.append(String.format("%02x", b & 0xff));
            }
            return sb.toString();
        }
        catch (Exception e) {
            return "";
        }
    }
}
