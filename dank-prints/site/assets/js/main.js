/* Dank Prints — small progressive enhancements. Everything works without JS
   except the neon previewer and the form's inline validation. */
(function () {
  "use strict";
  var doc = document.documentElement;
  doc.classList.remove("no-js");
  doc.classList.add("js");

  /* ---------- Mobile nav ---------- */
  var toggle = document.querySelector(".nav-toggle");
  var nav = document.getElementById("site-nav");
  if (toggle && nav) {
    var setOpen = function (open) {
      toggle.setAttribute("aria-expanded", String(open));
      nav.classList.toggle("is-open", open);
      toggle.querySelector(".nav-toggle-label").textContent = open ? "Close" : "Menu";
    };
    toggle.addEventListener("click", function () {
      setOpen(toggle.getAttribute("aria-expanded") !== "true");
    });
    document.addEventListener("keydown", function (e) {
      if (e.key === "Escape" && toggle.getAttribute("aria-expanded") === "true") {
        setOpen(false);
        toggle.focus();
      }
    });
    window.matchMedia("(min-width: 961px)").addEventListener("change", function (mq) {
      if (mq.matches) setOpen(false);
    });
  }

  /* ---------- Neon sign previewer ---------- */
  var lab = document.getElementById("neon-lab");
  if (lab) {
    var out = document.getElementById("neon-text");
    var textIn = document.getElementById("neon-input");
    var sizeIn = document.getElementById("neon-width");
    var sizeTag = document.getElementById("neon-size-tag");
    var quoteBtn = document.getElementById("neon-quote");
    var powerBtn = document.getElementById("neon-power");
    var colourNames = { "#FF4FA3": "Hot pink", "#3DB8FF": "Ice blue", "#FFD23F": "Warm yellow", "#7CFF6B": "Acid green", "#FF7A2F": "Orange", "#FFF4E0": "Warm white", "#B36BFF": "Purple" };

    var render = function () {
      var t = textIn.value.trim() || "Stay dank";
      out.textContent = t;
      var colour = lab.querySelector('input[name="neon-colour"]:checked').value;
      var font = lab.querySelector('input[name="neon-font"]:checked').value;
      out.style.setProperty("--glow", colour);
      out.classList.toggle("is-script", font === "script");
      // Scale the preview text down for longer phrases so it stays on the board.
      var len = Math.max(t.length, 4);
      var wallW = out.closest(".neon-wall").clientWidth - 120;
      var px = Math.max(26, Math.min(96, (wallW * 1.75) / len));
      out.style.setProperty("--neon-size", px + "px");
      var w = Number(sizeIn.value);
      var h = Math.round(w * Math.min(0.6, Math.max(0.18, 3.2 / len)));
      sizeTag.textContent = "Approx. " + w + " × " + h + " cm";
      sizeIn.setAttribute("aria-valuetext", w + " centimetres wide");
      document.getElementById("neon-width-out").textContent = w + " cm";
    };
    lab.addEventListener("input", render);
    lab.addEventListener("change", render);
    powerBtn.addEventListener("click", function () {
      var off = out.classList.toggle("is-off");
      powerBtn.setAttribute("aria-pressed", String(!off));
      powerBtn.textContent = off ? "Switch it on" : "Switch it off";
      if (!off) {
        out.classList.remove("is-flicker");
        void out.offsetWidth;
        out.classList.add("is-flicker");
      }
    });
    quoteBtn.addEventListener("click", function () {
      var colour = lab.querySelector('input[name="neon-colour"]:checked').value;
      var font = lab.querySelector('input[name="neon-font"]:checked').value;
      try {
        sessionStorage.setItem("dp-neon", JSON.stringify({
          text: textIn.value.trim() || "Stay dank",
          colour: colourNames[colour] || colour,
          font: font === "script" ? "Script" : "Rounded",
          width: sizeIn.value
        }));
      } catch (e) { /* private mode: the form still works, just not prefilled */ }
    });
    window.addEventListener("resize", render);
    render();
  }

  /* ---------- Quote form ---------- */
  var form = document.getElementById("quote-form");
  if (form) {
    var params = new URLSearchParams(window.location.search);
    var service = params.get("service");
    var select = form.querySelector("#q-service");
    if (service && select.querySelector('option[value="' + service + '"]')) select.value = service;

    try {
      var neon = JSON.parse(sessionStorage.getItem("dp-neon") || "null");
      if (neon && service === "neon") {
        var details = form.querySelector("#q-details");
        if (!details.value) {
          details.value = "Neon sign: \"" + neon.text + "\"\nColour: " + neon.colour + "\nLettering: " + neon.font + "\nRough width: " + neon.width + " cm\nWhere it's going: ";
        }
      }
    } catch (e) { /* ignore */ }

    var status = document.getElementById("form-status");
    var messages = {
      "q-name": "Add your name so we know who we're talking to.",
      "q-email": "Add an email address like name@example.com. That's where your quote and payment link go.",
      "q-service": "Pick the closest service. Not sure? Choose \"Not sure yet\".",
      "q-details": "Tell us a bit about the job: what it is, roughly how big, and how many.",
      "q-consent": "Tick this so we can use your details to reply."
    };

    var showError = function (field, msg) {
      var err = document.getElementById(field.id + "-error");
      field.setAttribute("aria-invalid", msg ? "true" : "false");
      if (err) err.textContent = msg || "";
    };
    var check = function (field) {
      var ok = field.type === "checkbox" ? field.checked : field.checkValidity();
      showError(field, ok ? "" : messages[field.id]);
      return ok;
    };

    form.querySelectorAll("[required]").forEach(function (f) {
      f.addEventListener("blur", function () { if (f.value || f.type === "checkbox") check(f); });
      f.addEventListener("input", function () { if (f.getAttribute("aria-invalid") === "true") check(f); });
      f.addEventListener("change", function () { if (f.getAttribute("aria-invalid") === "true") check(f); });
    });

    form.addEventListener("submit", function (e) {
      e.preventDefault();
      var firstBad = null;
      form.querySelectorAll("[required]").forEach(function (f) {
        if (!check(f) && !firstBad) firstBad = f;
      });
      if (firstBad) {
        status.hidden = false;
        status.className = "form-status is-error";
        status.textContent = "A couple of things need fixing before we can send this. They're marked below.";
        firstBad.focus();
        return;
      }

      var endpoint = form.getAttribute("data-endpoint");
      var btn = form.querySelector("button[type=submit]");
      btn.disabled = true;
      btn.textContent = "Sending…";

      // TODO (pre-launch): set data-endpoint on the form to a form handler
      // (Formspree, Web3Forms, a Cloudflare Worker, etc.). Until then the form
      // runs in demo mode and says so, rather than pretending it sent.
      if (!endpoint) {
        setTimeout(function () {
          status.hidden = false;
          status.className = "form-status is-ok";
          status.textContent = "Demo mode: the form is working but isn't connected to an inbox yet, so nothing was sent. Hook up the form endpoint before launch.";
          btn.disabled = false;
          btn.textContent = "Send my quote request";
          status.focus();
        }, 500);
        return;
      }

      fetch(endpoint, { method: "POST", body: new FormData(form), headers: { Accept: "application/json" } })
        .then(function (r) {
          if (!r.ok) throw new Error("bad status");
          form.reset();
          status.hidden = false;
          status.className = "form-status is-ok";
          status.textContent = "Sent. We'll reply with a fixed price and a secure Stripe payment link, usually within one working day.";
          try { sessionStorage.removeItem("dp-neon"); } catch (err) { /* ignore */ }
        })
        .catch(function () {
          status.hidden = false;
          status.className = "form-status is-error";
          status.textContent = "That didn't send. Check your connection and try again, or email hello@dankprints.co.uk with the same details.";
        })
        .finally(function () {
          btn.disabled = false;
          btn.textContent = "Send my quote request";
          status.focus();
        });
    });
  }
})();
