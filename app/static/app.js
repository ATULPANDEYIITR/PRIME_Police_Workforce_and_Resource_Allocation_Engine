(() => {
  "use strict";

  const byId = (id) => document.getElementById(id);
  const state = { user: null, plans: [], users: [] };

  function cookie(name) {
    const prefix = name + "=";
    const part = document.cookie.split(";").map((value) => value.trim()).find((value) => value.startsWith(prefix));
    return part ? decodeURIComponent(part.slice(prefix.length)) : "";
  }

  async function api(path, options = {}) {
    const method = (options.method || "GET").toUpperCase();
    const headers = new Headers(options.headers || {});
    const isForm = options.body instanceof FormData;
    if (options.body && !isForm && typeof options.body === "object") {
      headers.set("Content-Type", "application/json");
      options.body = JSON.stringify(options.body);
    }
    if (!["GET", "HEAD", "OPTIONS"].includes(method)) {
      const csrf = cookie("prime_csrf");
      if (csrf) headers.set("X-CSRF-Token", csrf);
    }
    const response = await fetch(path, { ...options, method, headers, credentials: "same-origin" });
    const contentType = response.headers.get("content-type") || "";
    const data = contentType.includes("application/json") ? await response.json() : null;
    if (!response.ok) {
      const error = new Error(data?.detail || "The request could not be completed.");
      error.status = response.status;
      throw error;
    }
    return data;
  }

  function toast(message, isError = false) {
    const node = byId("toast");
    node.textContent = message;
    node.classList.toggle("error", isError);
    node.classList.add("visible");
    window.clearTimeout(toast.timer);
    toast.timer = window.setTimeout(() => node.classList.remove("visible"), 4200);
  }

  function showWorkspace(user) {
    state.user = user;
    byId("login-view").hidden = true;
    byId("workspace-view").hidden = false;
    byId("current-user").textContent = user.username;
    byId("current-role").textContent = user.role.toUpperCase();
    byId("user-avatar").textContent = user.username.slice(0, 1).toUpperCase();
    byId("welcome-title").textContent = "Good day, " + user.username;
    document.querySelectorAll("[data-planner-only]").forEach((node) => {
      node.hidden = !["admin", "planner"].includes(user.role);
    });
    byId("admin-section").hidden = user.role !== "admin";
    refresh();
    if (user.role === "admin") {
      loadUsers();
      loadAudit();
    }
  }

  function showLogin() {
    state.user = null;
    byId("workspace-view").hidden = true;
    byId("login-view").hidden = false;
    byId("password").value = "";
  }

  function createText(tag, className, text) {
    const element = document.createElement(tag);
    if (className) element.className = className;
    if (text !== undefined) element.textContent = text;
    return element;
  }

  function addDownload(parent, href, label) {
    const link = createText("a", "report-link", label);
    link.href = href;
    parent.append(link);
  }

  function renderPlans(items) {
    const root = byId("plans-container");
    root.replaceChildren();
    byId("scenario-count").textContent = items.length + (items.length === 1 ? " scenario" : " scenarios");
    if (!items.length) {
      const empty = createText("div", "empty-state");
      empty.append(createText("span", "", "▤"), createText("strong", "", "No planning scenarios yet"),
        createText("p", "", "Upload a roster and demand file to create your first scenario."));
      root.append(empty);
      return;
    }
    items.forEach((plan) => {
      const card = createText("article", "plan-card");
      const header = createText("div", "plan-card-header");
      const titleBlock = createText("div", "plan-title-block");
      titleBlock.append(createText("span", "plan-kicker", "VALIDATED SCENARIO"),
        createText("h3", "", plan.name),
        createText("p", "plan-meta", plan.officer_count + " officers · " + plan.demand_rows + " demand rows"));
      header.append(titleBlock, createText("span", "count-pill", plan.run_count + " completed runs"));
      card.append(header);
      card.append(createText("p", "plan-created", "Created " + new Date(plan.created_at).toLocaleString() + " by " + plan.created_by));
      const actions = createText("div", "plan-actions");
      const details = createText("button", "button secondary", "View details");
      details.type = "button";
      details.addEventListener("click", () => viewPlan(plan.id));
      actions.append(details);
      if (["admin", "planner"].includes(state.user.role)) {
        const run = createText("button", "button primary", "Generate allocation →");
        run.type = "button";
        run.addEventListener("click", () => generateAllocation(plan));
        actions.append(run);
      }
      card.append(actions);
      const detailsPanel = createText("div", "plan-details");
      detailsPanel.id = "details-" + plan.id;
      detailsPanel.hidden = true;
      card.append(detailsPanel);
      root.append(card);
    });
  }

  async function refresh() {
    try {
      const [metrics, plans] = await Promise.all([api("/api/v1/metrics"), api("/api/v1/plans")]);
      byId("metric-plans").textContent = metrics.plans.toLocaleString();
      byId("metric-runs").textContent = metrics.completed_runs.toLocaleString();
      byId("metric-assigned").textContent = metrics.assigned_slots.toLocaleString();
      byId("metric-unfilled").textContent = metrics.unfilled_slots.toLocaleString();
      state.plans = plans.items;
      renderPlans(state.plans);
    } catch (error) {
      toast(error.message, true);
    }
  }

  async function viewPlan(id) {
    const panel = byId("details-" + id);
    if (!panel.hidden) {
      panel.hidden = true;
      return;
    }
    try {
      const result = await api("/api/v1/plans/" + encodeURIComponent(id));
      panel.replaceChildren();
      panel.append(createText("h4", "", "Allocation history"));
      if (!result.runs.length) {
        panel.append(createText("p", "muted", "No allocations have been generated for this scenario."));
      }
      result.runs.forEach((run) => {
        const line = createText("div", "run-row");
        const description = createText("span", "", new Date(run.created_at).toLocaleString() +
          " · " + run.assigned_count + " assigned · " + run.unfilled_slots + " unfilled · " +
          run.minimum_rest_hours + "h minimum rest");
        line.append(description);
        if (run.status === "completed") {
          const links = createText("div", "run-links");
          addDownload(links, "/api/v1/runs/" + run.id + "/assignments.csv", "Assignments CSV");
          addDownload(links, "/api/v1/runs/" + run.id + "/unfilled.csv", "Unfilled CSV");
          line.append(links);
        }
        panel.append(line);
      });
      panel.hidden = false;
    } catch (error) {
      toast(error.message, true);
    }
  }

  async function generateAllocation(plan) {
    const answer = window.prompt("Minimum rest between shifts in hours (0-168):", "8");
    if (answer === null) return;
    const rest = Number(answer);
    if (!Number.isFinite(rest) || rest < 0 || rest > 168) {
      toast("Enter a valid rest interval from 0 to 168 hours.", true);
      return;
    }
    try {
      const result = await api("/api/v1/plans/" + encodeURIComponent(plan.id) + "/allocate", {
        method: "POST", body: { minimum_rest_hours: rest }
      });
      toast("Allocation completed: " + result.assigned_count + " assigned, " + result.unfilled_slots + " unfilled.");
      await refresh();
      await viewPlan(plan.id);
    } catch (error) {
      toast(error.message, true);
    }
  }

  async function loadUsers() {
    try {
      const result = await api("/api/v1/users");
      state.users = result.items;
      const root = byId("users-container");
      root.replaceChildren();
      result.items.forEach((user) => {
        const row = createText("div", "user-row");
        const text = createText("div", "user-row-text");
        text.append(createText("strong", "", user.username),
          createText("small", "", user.role.toUpperCase() + (user.disabled ? " · DISABLED" : " · ACTIVE")));
        row.append(text);
        if (user.id !== state.user.id) {
          const action = createText("button", "button " + (user.disabled ? "secondary" : "danger"),
            user.disabled ? "Enable" : "Disable");
          action.type = "button";
          action.addEventListener("click", async () => {
            try {
              await api("/api/v1/users/" + user.id, { method: "PATCH", body: { disabled: !user.disabled } });
              toast("Account status updated.");
              await loadUsers();
            } catch (error) { toast(error.message, true); }
          });
          row.append(action);
        }
        root.append(row);
      });
    } catch (error) { toast(error.message, true); }
  }

  async function loadAudit() {
    try {
      const result = await api("/api/v1/audit?limit=30");
      const root = byId("audit-container");
      root.replaceChildren();
      if (!result.items.length) root.append(createText("p", "muted", "No audit events recorded."));
      result.items.forEach((entry) => {
        const row = createText("div", "audit-row");
        row.append(createText("strong", "", entry.action),
          createText("span", "", entry.actor || "System"),
          createText("small", "", new Date(entry.created_at).toLocaleString()));
        root.append(row);
      });
    } catch (error) { toast(error.message, true); }
  }

  byId("login-form").addEventListener("submit", async (event) => {
    event.preventDefault();
    byId("login-error").textContent = "";
    try {
      const result = await api("/api/v1/auth/login", {
        method: "POST",
        body: { username: byId("username").value.trim(), password: byId("password").value }
      });
      showWorkspace(result.user);
    } catch (error) {
      byId("login-error").textContent = error.message;
    }
  });

  byId("change-password-button").addEventListener("click", () => {
    byId("password-error").textContent = "";
    byId("change-password-form").reset();
    byId("change-password-dialog").showModal();
    byId("current-password").focus();
  });

  byId("cancel-password-change").addEventListener("click", () => {
    byId("change-password-dialog").close();
  });

  byId("change-password-form").addEventListener("submit", async (event) => {
    event.preventDefault();
    const currentPassword = byId("current-password").value;
    const newPassword = byId("new-password-value").value;
    if (newPassword.length < 12 || newPassword.length > 256) {
      byId("password-error").textContent = "New password must contain 12 to 256 characters.";
      return;
    }
    try {
      await api("/api/v1/auth/password", {
        method: "POST",
        body: { current_password: currentPassword, new_password: newPassword }
      });
      byId("change-password-dialog").close();
      showLogin();
      toast("Password changed. Sign in with your new password.");
    } catch (error) {
      byId("password-error").textContent = error.message;
    }
  });

  byId("logout-button").addEventListener("click", async () => {
    try { await api("/api/v1/auth/logout", { method: "POST" }); }
    catch (error) { toast(error.message, true); }
    showLogin();
  });

  byId("refresh-button").addEventListener("click", refresh);

  byId("officers-file").addEventListener("change", (event) => {
    byId("officers-file-name").textContent = event.target.files[0]?.name || "No file selected";
  });
  byId("demand-file").addEventListener("change", (event) => {
    byId("demand-file-name").textContent = event.target.files[0]?.name || "No file selected";
  });

  byId("scenario-form").addEventListener("submit", async (event) => {
    event.preventDefault();
    const button = byId("create-scenario-button");
    button.disabled = true;
    button.textContent = "Validating files…";
    try {
      const body = new FormData(event.currentTarget);
      await api("/api/v1/plans", { method: "POST", body });
      event.currentTarget.reset();
      byId("officers-file-name").textContent = "No file selected";
      byId("demand-file-name").textContent = "No file selected";
      toast("Scenario validated and saved.");
      await refresh();
    } catch (error) { toast(error.message, true); }
    finally { button.disabled = false; button.textContent = "Validate and save scenario →"; }
  });

  byId("user-form").addEventListener("submit", async (event) => {
    event.preventDefault();
    try {
      await api("/api/v1/users", {
        method: "POST",
        body: { username: byId("new-username").value.trim(),
          password: byId("new-password").value, role: byId("new-role").value }
      });
      event.currentTarget.reset();
      toast("Account created.");
      await loadUsers();
    } catch (error) { toast(error.message, true); }
  });

  async function initialize() {
    try {
      const result = await api("/api/v1/auth/me");
      showWorkspace(result.user);
    } catch (_) {
      showLogin();
    }
  }

  initialize();
})();
