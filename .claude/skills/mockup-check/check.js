// mockup-check: measures a Lockstep v2 mockup page by page. Pass this whole file to the browser's JavaScript tool
// on the mockup's tab; the value of its last expression is the report. Reads the mockup's own `state.view` and
// `render()`, draws each view in turn, then gives the view it found back. Changes nothing else.
(() =>
{
	const Views = ['track', 'pattern', 'mix', 'library'];
	const Sizes = [13, 15, 18, 22, 26];		// the type scale (ticket 40, v22)
	const Right = 1584;						// the 16 px margin of the 1600 px screen
	const MinW = 24, MinH = 24;				// a target smaller than this is reported
	const S = document.getElementById('screen');
	if(!S || typeof render !== 'function' || typeof state !== 'object')
		return {error: 'not a v2 mockup: needs #screen, render() and state'};
	const B = S.getBoundingClientRect(), k = B.width / 1600;
	const box = e =>
	{
		const r = e.getBoundingClientRect();
		return {x: (r.left - B.left) / k, y: (r.top - B.top) / k, w: r.width / k, h: r.height / k};
	};
	const shown = e => e.textContent && getComputedStyle(e).visibility !== 'hidden' &&
		getComputedStyle(e).display !== 'none';
	const round = b => [b.x, b.y, b.w, b.h].map(Math.round).join(',');

	const measureView = () =>
	{
		const texts = [...S.querySelectorAll('.t')].filter(shown).map(e => ({e, s: e.textContent, ...box(e)}));
		const overlaps = [];
		for(let i = 0; i < texts.length; ++i)
			for(let j = i + 1; j < texts.length; ++j)
			{
				const a = texts[i], c = texts[j];
				if(a.x < c.x + c.w - 0.5 && c.x < a.x + a.w - 0.5 && a.y < c.y + c.h - 0.5 && c.y < a.y + a.h - 0.5)
					overlaps.push(a.s + ' @' + round(a) + ' / ' + c.s + ' @' + round(c));
			}
		const pastRight = texts.filter(t => t.x + t.w > Right + 0.5).map(t => t.s + ' ends at ' + Math.round(t.x + t.w));
		const offSizes = {};
		const colours = {};
		for(const t of texts)
		{
			const st = getComputedStyle(t.e), px = Math.round(parseFloat(st.fontSize));
			if(!Sizes.includes(px))
				offSizes[px] = (offSizes[px] || []).concat(t.s).slice(0, 4);
			colours[st.color] = (colours[st.color] || 0) + 1;
		}
		// Targets: anything the pointer acts on (a hand or copy cursor), its hit box its ::before where it has one
		const small = [];
		for(const e of S.querySelectorAll('*'))
		{
			const st = getComputedStyle(e);
			if(!['pointer', 'copy'].includes(st.cursor) || st.visibility === 'hidden' || st.display === 'none')
				continue;
			if(e.parentElement && getComputedStyle(e.parentElement).cursor === st.cursor && e.parentElement !== S)
				continue;
			// Drawn under a hit zone of its own (Mix's M and S): the zone on top is what the pointer meets
			const r = e.getBoundingClientRect();
			const top = document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2);
			if(top && top !== e && !e.contains(top) && ['pointer', 'copy'].includes(getComputedStyle(top).cursor))
				continue;
			const b = box(e), pre = getComputedStyle(e, '::before');
			const w = Math.max(b.w, pre.content !== 'none' ? parseFloat(pre.width) || 0 : 0);
			const h = Math.max(b.h, pre.content !== 'none' ? parseFloat(pre.height) || 0 : 0);
			if(w < MinW || h < MinH)
				small.push((e.textContent || e.className || e.tagName).slice(0, 16) + ' ' + Math.round(w) + 'x' +
					Math.round(h));
		}
		return {texts: texts.length, overlaps, pastRight, offSizes, colours, smallTargets: small.slice(0, 20),
			smallCount: small.length};
	};

	const was = state.view, report = {};
	for(const v of Views)
	{
		state.view = v;
		try { render(); report[v] = measureView(); }
		catch(err) { report[v] = {error: String(err)}; }
	}
	state.view = was;
	render();
	report.ok = Views.every(v => !report[v].error && !report[v].overlaps.length && !report[v].pastRight.length &&
		!Object.keys(report[v].offSizes).length && !report[v].smallCount);
	return report;
})()
