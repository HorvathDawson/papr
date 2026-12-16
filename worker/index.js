// Serves the built site (dist/papr/) at /papr/: project page, phone app, flasher.
// dawsonhorvath.com reaches it through the portfolio site's Worker, which
// forwards /papr/* here over a service binding. On this Worker's own
// workers.dev address the bare root redirects to the site.
export default {
  async fetch(request, env) {
    const url = new URL(request.url);
    if (url.pathname === '/') return Response.redirect(new URL('/papr/', url), 302);
    return env.ASSETS.fetch(request);
  },
};
