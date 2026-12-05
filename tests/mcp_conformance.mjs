// Optional MCP conformance run against the official TypeScript SDK (EV-46).
//
// This is not part of ctest: it needs a real MCP client dependency. Run it from
// a directory with the SDK installed (see documents/mcp-conformance.md):
//
//   npm install @modelcontextprotocol/sdk@1.32.2
//   MCP_BIN=/abs/path/to/voyabon-mcp \
//   MCP_PROJECT=/abs/path/to/projects/cardforge \
//   node tests/mcp_conformance.mjs
//
// It exercises the supported 2025-06-18 subset: initialize, ping, tools/list,
// read tools (check_project, run_simulation, get_project_schema), the write
// tool compile_project on a temp copy, and the --allow-write trust boundary.

import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import process from "node:process";

import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import { EmptyResultSchema } from "@modelcontextprotocol/sdk/types.js";

const bin = process.env.MCP_BIN;
const project = process.env.MCP_PROJECT;
if (!bin || !project) {
  console.error("usage: set MCP_BIN and MCP_PROJECT environment variables");
  process.exit(2);
}
if (!fs.existsSync(bin)) {
  console.error(`MCP_BIN does not exist: ${bin}`);
  process.exit(2);
}
if (!fs.existsSync(project)) {
  console.error(`MCP_PROJECT does not exist: ${project}`);
  process.exit(2);
}

async function connect(args) {
  const transport = new StdioClientTransport({
    command: bin,
    args,
    stderr: "pipe",
  });
  const client = new Client(
    { name: "voyabon-conformance", version: "1.0.0" },
    { capabilities: {} },
  );
  await client.connect(transport);
  return client;
}

function toolResult(result) {
  assert.equal(result.isError, false, JSON.stringify(result));
  assert.ok(Array.isArray(result.content) && result.content.length > 0);
  assert.equal(result.content[0].type, "text");
  return JSON.parse(result.content[0].text);
}

const tempProject = fs.mkdtempSync(path.join(os.tmpdir(), "voyabon-conformance-"));
fs.cpSync(project, tempProject, { recursive: true });

const summary = { client: "typescript-sdk", protocolVersion: "2025-06-18" };

try {
  const client = await connect(["--no-audit", "--allow-write"]);
  try {
    const server = client.getServerVersion();
    assert.equal(server.name, "voyabon-mcp");
    assert.equal(server.version, "1.0.0");

    await client.ping();
    summary.ping = "ok";

    const { tools } = await client.listTools();
    const names = tools.map((tool) => tool.name).sort();
    assert.deepEqual(names, [
      "add_effect",
      "check_project",
      "compile_project",
      "create_card",
      "get_project_schema",
      "run_simulation",
    ]);
    for (const tool of tools) {
      assert.equal(tool.inputSchema.type, "object", `${tool.name} input schema`);
    }
    summary.tools = names;

    const schema = toolResult(
      await client.callTool({
        name: "get_project_schema",
        arguments: { kind: "all" },
      }),
    );
    assert.equal(schema.valid, true);
    for (const def of ["project", "card", "match_config", "deck", "duel", "duel_effect"]) {
      assert.ok(schema.schema.$defs[def], `missing schema def ${def}`);
    }
    summary.schemaDefs = Object.keys(schema.schema.$defs).sort();

    const check = toolResult(
      await client.callTool({
        name: "check_project",
        arguments: { projectPath: tempProject, simulate: true },
      }),
    );
    assert.equal(check.ok, true);
    assert.equal(check.valid, true);
    summary.check = "ok";

    const simulation = toolResult(
      await client.callTool({
        name: "run_simulation",
        arguments: { projectPath: tempProject, matches: 4, jobs: 1 },
      }),
    );
    assert.equal(simulation.valid, true);
    assert.equal(simulation.matches, 4);
    summary.simulation = "ok";

    const compiled = toolResult(
      await client.callTool({
        name: "compile_project",
        arguments: { projectPath: tempProject },
      }),
    );
    assert.equal(compiled.valid, true);
    assert.ok(compiled.files.length >= 1);
    summary.compile = "ok";

    await assert.rejects(
      client.request({ method: "bogus/method" }, EmptyResultSchema),
      (error) => {
        assert.equal(error.code, -32601);
        return true;
      },
    );
    summary.unknownMethod = "rejected -32601";
  } finally {
    await client.close();
  }

  // The same tool is refused when the server is launched without write access.
  const readOnly = await connect(["--no-audit"]);
  try {
    const denied = await readOnly.callTool({
      name: "compile_project",
      arguments: { projectPath: tempProject },
    });
    assert.equal(denied.isError, true);
    assert.match(denied.content[0].text, /write permission denied/);
    summary.writeGate = "denied without --allow-write";
  } finally {
    await readOnly.close();
  }

  summary.ok = true;
  console.log(JSON.stringify(summary, null, 2));
} finally {
  fs.rmSync(tempProject, { recursive: true, force: true });
}
