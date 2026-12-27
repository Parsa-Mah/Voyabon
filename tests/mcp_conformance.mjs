// Optional MCP conformance run against the official TypeScript SDK (EV-46).
//
// This is not part of ctest: it needs a real MCP client dependency. Run it from
// a directory with the SDK installed (see documents/mcp-conformance.md):
//
//   npm install @modelcontextprotocol/client@2.5.0
//   MCP_BIN=/abs/path/to/voyabon-mcp \
//   MCP_PROJECT=/abs/path/to/projects/cardforge \
//   node tests/mcp_conformance.mjs
//
// It exercises the supported legacy 2025-06-18 subset: initialize, ping,
// tools/list, schema, check/simulation read tools, skills, the write tool
// compile_project on a temp copy, unknown-method rejection, and the
// --allow-write trust boundary.

import assert from "node:assert/strict";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import process from "node:process";

import { Client } from "@modelcontextprotocol/client";
import { StdioClientTransport } from "@modelcontextprotocol/client/stdio";
import { EmptyResultSchema } from "@modelcontextprotocol/core";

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

const skillsRoot = path.resolve(project, "..", "..", "skills");
const hasSkills = fs.existsSync(path.join(skillsRoot, "card-design", "SKILL.md"));
const baseArgs = hasSkills ? ["--skills-root", skillsRoot] : [];

const summary = { client: "typescript-sdk 2.x (client/core 2.5.0)", protocolVersion: "2025-06-18" };

try {
  const client = await connect(["--no-audit", "--allow-write", ...baseArgs]);
  try {
    const server = client.getServerVersion();
    assert.equal(server.name, "voyabon-mcp");
    assert.equal(server.version, "1.1.0");

    await client.ping();
    summary.ping = "ok";

    const { tools } = await client.listTools();
    const names = tools.map((tool) => tool.name).sort();
    assert.deepEqual(names, [
      "add_effect",
      "check_project",
      "compile_project",
      "create_card",
      "create_template",
      "delete_asset",
      "delete_template",
      "diagnose_replay",
      "get_asset",
      "get_project_schema",
      "get_skill",
      "get_template",
      "import_asset",
      "list_assets",
      "list_skills",
      "list_templates",
      "run_simulation",
      "update_asset",
      "update_template",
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
    for (const def of [
      "asset",
      "campaign",
      "card",
      "card_template",
      "deck",
      "duel",
      "duel_effect",
      "effect",
      "match_config",
      "project",
    ]) {
      assert.ok(schema.schema.$defs[def], `missing schema def ${def}`);
    }
    summary.schemaDefs = Object.keys(schema.schema.$defs).sort();

    const assets = toolResult(
      await client.callTool({
        name: "list_assets",
        arguments: { projectPath: tempProject },
      }),
    );
    assert.equal(assets.valid, true);

    const templates = toolResult(
      await client.callTool({
        name: "list_templates",
        arguments: { projectPath: tempProject },
      }),
    );
    assert.equal(templates.valid, true);

    const skills = toolResult(
      await client.callTool({
        name: "list_skills",
        arguments: { projectPath: tempProject },
      }),
    );
    assert.equal(skills.valid, true);
    if (hasSkills) {
      assert.ok(Array.isArray(skills.skills) && skills.skills.length >= 1);
      summary.skills = skills.skills.length;
      const skill = toolResult(
        await client.callTool({
          name: "get_skill",
          arguments: { projectPath: tempProject, name: "card-design" },
        }),
      );
      assert.equal(skill.valid, true);
      assert.equal(skill.skill.name, "card-design");
    }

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
  const readOnly = await connect(["--no-audit", ...baseArgs]);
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
