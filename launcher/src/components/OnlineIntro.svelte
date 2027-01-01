<script lang="ts">
  // "Playing online": shown once, on a new installation. Both switches start on, and nothing is
  // shared before Continue. The first one is for a profile made later: the hub makes every
  // profile invisible (core/src/player/desk.rs, `greet`).
  import { app, saveConfig } from "$lib/app.svelte";
  import { modal } from "$lib/portal";

  import Icon from "./Icon.svelte";

  const shown = $derived(!!app.config?.setupComplete && !app.config.onlineAsked);
  /** Only a desktop has a Discord app that reads the status. */
  const onDesktop = $derived(["windows", "linux", "macos"].includes(app.info?.platform ?? ""));
  let online = $state(true);
  let discord = $state(true);

  async function done() {
    if (!app.config) return;
    await saveConfig({
      ...app.config,
      onlineAsked: true,
      appearOnline: online,
      discordRpc: onDesktop && discord,
    });
  }
</script>

{#if shown}
  <div class="overlay" role="presentation" {@attach modal}>
    <div class="backdrop"></div>
    <div class="modal rise" role="dialog" aria-modal="true" aria-labelledby="online-intro-title">
      <div class="header">
        <Icon name="share" size={20} />
        <h2 id="online-intro-title">Playing online</h2>
      </div>
      <div class="body">
        <p class="lead">Choose who sees when you play. You can change both later.</p>
        <div>
          <label class="setting">
            <span class="text">
              <strong>Show friends when I'm online</strong>
              <small>For your multiplayer profile, once you make one.</small>
            </span>
            <input type="checkbox" role="switch" class="switch" bind:checked={online} />
          </label>
          {#if onDesktop}
            <label class="setting">
              <span class="text">
                <strong>Show in Discord</strong>
                <small>Your status says when you are playing.</small>
              </span>
              <input type="checkbox" role="switch" class="switch" bind:checked={discord} />
            </label>
          {/if}
        </div>
      </div>
      <div class="actions">
        <button class="primary" onclick={() => void done()}>Continue</button>
      </div>
    </div>
  </div>
{/if}

<style>
  .overlay {
    position: fixed;
    inset: 0;
    z-index: 100;
    display: flex;
    align-items: center;
    justify-content: center;
    padding: 24px;
  }

  .backdrop {
    position: absolute;
    inset: 0;
    background: color-mix(in srgb, var(--ink-deep) 75%, transparent);
    backdrop-filter: blur(4px);
  }

  .modal {
    position: relative;
    z-index: 1;
    display: flex;
    flex-direction: column;
    width: 100%;
    max-width: 560px;
    max-height: 100%;
    overflow: hidden;
    border-radius: var(--radius);
    background: var(--card);
    box-shadow: var(--shadow);
    --control: var(--control-card);
    --control-hi: var(--control-card-hi);
  }

  .header {
    display: flex;
    align-items: center;
    gap: 10px;
    padding: 18px 24px;
    border-bottom: 1px solid var(--line);
    background: var(--card-hi);
    color: var(--amber);
  }

  h2 {
    margin: 0;
    color: var(--text);
    font-family: var(--font-head);
    font-size: 1.125rem;
    font-weight: 600;
  }

  .body {
    display: flex;
    flex-direction: column;
    gap: 14px;
    padding: 20px 24px;
    overflow-y: auto;
  }

  .lead {
    margin: 0;
    color: var(--body);
    font-size: 0.875rem;
  }

  .actions {
    display: flex;
    align-items: center;
    justify-content: flex-end;
    gap: 12px;
    padding: 16px 24px;
    border-top: 1px solid var(--line);
    background: var(--card-hi);
  }

  @media (max-width: 520px) {
    .actions {
      flex-wrap: wrap;
    }
  }
</style>
