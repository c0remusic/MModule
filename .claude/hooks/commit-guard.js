// PreToolUse hook (Bash, PowerShell): holds back a `git commit` or `git push` that CLAUDE.md's gate rule forbids.
//
// A commit is refused when
//   - it would take a file never to be committed (FORBIDDEN below), or
//   - it takes a file outside .scratch/, docs/, .claude/ and *.md, and no green gate covers it: the newest gate log run on
//     this HEAD must end on GATE GREEN, and no file the commit takes may have changed after that gate started.
// A push is refused when its range holds a merge commit and no green gate ran on HEAD after it (rule 4 of the
// global CLAUDE.md: the merged tree is a tree no gate has seen).
//
// Gate logs: every *.log in C:/dev/elektron/elektron-work and %TEMP%/module-gate.log, whose first line gate.ps1
// writes as "MoDule gate <yyyy-MM-dd HH:mm:ss>, <short HEAD>". Exit 2 with the reason on stderr blocks the call.
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');

const LogDirs = ['C:/dev/elektron/elektron-work'];
const LogFiles = [path.join(os.tmpdir(), 'module-gate.log')];
const FORBIDDEN = [
	[/^\.scratch\/elektron-drums\/spec-v1\.md$/, 'spec-v1.md stays local'],
	[/^\.scratch\/elektron-drums\/mockup\//, 'the v1 mockups stay local'],
	[/(^|\/)concepts\//, 'concepts/ stays local'],
	[/^edDrumsProcessorTest\.cpp$/, 'the root edDrumsProcessorTest.cpp is a stray copy'],
	[/(^|\/)edDrumsSyntaktExtra\./, 'edDrumsSyntaktExtra.* stays local'],
	[/^\.claude\/launch\.json$/, '.claude/launch.json stays local'],
];
const ungated = f => f.startsWith('.scratch/') || f.startsWith('docs/') || f.startsWith('.claude/') || f.endsWith('.md');

const block = why =>
{
	process.stderr.write('commit-guard: ' + why + '\n');
	process.exit(2);
};

let input = '';
process.stdin.on('data', d => input += d);
process.stdin.on('end', () =>
{
	let req;
	try { req = JSON.parse(input); } catch { process.exit(0); }
	const cmd = (req.tool_input && req.tool_input.command) || '';
	const cwd = req.cwd || process.cwd();
	// git, its own options (-c k=v, -C dir, --long), then the subcommand itself: not a path or a word that holds it
	const sub = s => new RegExp('\\bgit((\\s+-[cC]\\s+\\S+)|(\\s+--[\\w-]+(=\\S+)?))*\\s+' + s + '(?=\\s|$|[;&|])');
	const isCommit = sub('commit').test(cmd);
	const isPush = sub('push').test(cmd);
	if(!isCommit && !isPush)
		process.exit(0);

	const git = (...a) =>
	{
		try { return execFileSync('git', a, {cwd, encoding: 'utf8', stdio: ['ignore', 'pipe', 'ignore']}).trim(); }
		catch { return ''; }
	};
	const root = git('rev-parse', '--show-toplevel');
	if(!root)
		process.exit(0);
	const head = git('rev-parse', 'HEAD');

	// The newest green-or-red gate log run on this HEAD: {start, green}
	const gateOnHead = () =>
	{
		const files = LogFiles.slice();
		for(const d of LogDirs)
			try { for(const f of fs.readdirSync(d)) if(f.endsWith('.log')) files.push(path.join(d, f)); } catch {}
		let best = null;
		for(const f of files)
		{
			let lines;
			try { lines = fs.readFileSync(f, 'utf8').split(/\r?\n/).map(l => l.trim()).filter(Boolean); }
			catch { continue; }
			const m = lines.length && /^MoDule gate (\d{4}-\d\d-\d\d \d\d:\d\d:\d\d), ([0-9a-f]+)/.exec(lines[0]);
			if(!m || !head.startsWith(m[2]))
				continue;
			const start = new Date(m[1].replace(' ', 'T')).getTime();
			const last = lines[lines.length - 1];
			const done = last === 'GATE GREEN' || last === 'GATE RED';
			if(!best || start > best.start)
				best = {start, green: last === 'GATE GREEN', done, file: f};
		}
		return best;
	};

	if(isCommit)
	{
		// What the commit takes: the index, what a `git add` in the same command adds, what `commit -a` adds; with
		// `commit ... -- <paths>`, those paths alone (git commits them and leaves the rest of the index)
		// The commit's own arguments: from the subcommand to the end of its command, never a heredoc's text
		const at = sub('commit').exec(cmd);
		const commitArgs = /^[^;&|\n]*/.exec(cmd.slice(at.index + at[0].length))[0];
		const only = /(?:^|\s)--\s+(.+)$/.exec(commitArgs);
		const onlyPaths = only ? (only[1].match(/"[^"]*"|'[^']*'|\S+/g) || []).filter(a => !/^[<>]|^\d?>/.test(a))
			.map(a => a.replace(/^["']|["']$/g, '')) : [];
		const taken = new Set(only
			? git('ls-files', '--cached', '--others', '--exclude-standard', '--', ...onlyPaths).split('\n').filter(Boolean)
			: git('diff', '--cached', '--name-only').split('\n').filter(Boolean));
		for(const m of cmd.matchAll(/\bgit\s+add\s+([^;&|\n]*)/g))
		{
			const args = m[1].match(/"[^"]*"|'[^']*'|\S+/g) || [];
			const dry = git('add', '--dry-run', ...args.map(a => a.replace(/^["']|["']$/g, '')));
			for(const l of dry.split('\n'))
			{
				const f = /^add '(.*)'$/.exec(l.trim());
				if(f) taken.add(f[1]);
			}
		}
		if(/(?:^|\s)-[a-zA-Z]*a[a-zA-Z]*\b/.test(commitArgs) || /(?:^|\s)--all\b/.test(commitArgs))
			git('diff', '--name-only', 'HEAD').split('\n').filter(Boolean).forEach(f => taken.add(f));
		const files = [...taken];

		const bad = files.map(f => [f, FORBIDDEN.find(([re]) => re.test(f))]).filter(([, r]) => r);
		if(bad.length)
			block('never commit these: ' + bad.map(([f, [, why]]) => f + ' (' + why + ')').join('; ') +
				'. Unstage them with git restore --staged <file>.');

		const gated = files.filter(f => !ungated(f));
		if(!gated.length)
			process.exit(0);
		const gate = gateOnHead();
		if(!gate)
			block('no gate log on HEAD ' + head.slice(0, 8) + ' for ' + gated.length + ' file(s) such as ' + gated[0] +
				'. Run scripts\\windows\\gate.ps1 -Log C:/dev/elektron/elektron-work/<name>.log first.');
		if(!gate.done)
			block('the gate in ' + gate.file + ' has not finished. Read its verdict, then commit in a later call.');
		if(!gate.green)
			block('the last gate on HEAD is RED (' + gate.file + '). Fix it and gate again.');
		const late = gated.filter(f =>
		{
			try { return fs.statSync(path.join(root, f)).mtimeMs > gate.start; } catch { return false; }
		});
		if(late.length)
			block('changed after the gate of ' + gate.file + ' started: ' + late.slice(0, 5).join(', ') +
				(late.length > 5 ? ' and ' + (late.length - 5) + ' more' : '') + '. Gate again.');
		process.exit(0);
	}

	// Push: a merge commit in the range needs a green gate on HEAD started after HEAD was made
	const merges = git('rev-list', '--merges', '@{upstream}..HEAD');
	if(!merges)
		process.exit(0);
	const gate = gateOnHead();
	const madeAt = Number(git('log', '-1', '--format=%ct', 'HEAD')) * 1000;
	if(!gate || !gate.done || !gate.green || gate.start < madeAt)
		block('the push holds merge commit(s) ' + merges.split('\n').map(s => s.slice(0, 8)).join(', ') +
			' and no green gate ran on the merged HEAD. Gate the merged tree, then push in a separate call.');
	process.exit(0);
});
