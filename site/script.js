document.addEventListener("DOMContentLoaded", () => {
  const reduceMotion = window.matchMedia(
    "(prefers-reduced-motion: reduce)",
  ).matches;

  // =========================================================
  // CSS AUXILIAR CRIADO PELO JS
  // =========================================================

  const style = document.createElement("style");

  style.textContent = `
        /* Barra de progresso */

        .jls-progress {
            position: fixed;
            top: 0;
            left: 0;

            width: 0%;
            height: 3px;

            z-index: 9999;

            background: linear-gradient(
                90deg,
                #ff79c6,
                #bd93f9,
                #8be9fd,
                #50fa7b
            );

            box-shadow:
                0 0 10px rgba(189, 147, 249, .8),
                0 0 20px rgba(139, 233, 253, .4);

            transition: width .08s linear;
        }


        /* Menu ativo */

        nav a.jls-active {
            color: #f8f8f2;

            background: linear-gradient(
                90deg,
                rgba(189, 147, 249, .18),
                rgba(139, 233, 253, .07)
            );

            box-shadow:
                inset 2px 0 #bd93f9,
                0 0 15px rgba(189, 147, 249, .06);

            transform: translateX(4px);
        }


        /* Copy */

        .jls-copy {
            margin-left: 12px;

            border: 1px solid #44475a;

            background: #282a36;

            color: #b7b7c8;

            font-family: inherit;
            font-size: 11px;
            font-weight: 700;

            padding: 5px 9px;

            border-radius: 7px;

            cursor: pointer;

            transition:
                color .2s ease,
                border-color .2s ease,
                background .2s ease,
                box-shadow .2s ease;
        }

        .jls-copy:hover {
            color: #8be9fd;

            border-color: rgba(139, 233, 253, .5);

            box-shadow:
                0 0 12px rgba(139, 233, 253, .12);
        }

        .jls-copy.copied {
            color: #50fa7b;

            border-color: rgba(80, 250, 123, .5);

            box-shadow:
                0 0 12px rgba(80, 250, 123, .12);
        }


        /* Animação de entrada */

        .jls-reveal {
            opacity: 0;

            transform: translateY(26px);

            transition:
                opacity .65s ease,
                transform .65s cubic-bezier(.22, 1, .36, 1);
        }

        .jls-reveal.jls-visible {
            opacity: 1;

            transform: translateY(0);
        }


        /* Brilho do mouse */

        .jls-cursor-glow {
            position: fixed;

            width: 360px;
            height: 360px;

            left: 0;
            top: 0;

            border-radius: 50%;

            pointer-events: none;

            z-index: -1;

            opacity: .13;

            background: radial-gradient(
                circle,
                rgba(189, 147, 249, .9) 0%,
                rgba(139, 233, 253, .3) 35%,
                transparent 70%
            );

            filter: blur(18px);

            transform: translate(-50%, -50%);
        }


        /* Voltar para cima */

        .jls-top {
            position: fixed;

            right: 24px;
            bottom: 24px;

            width: 44px;
            height: 44px;

            display: grid;
            place-items: center;

            z-index: 999;

            border-radius: 13px;

            border: 1px solid rgba(189, 147, 249, .4);

            background:
                rgba(33, 34, 44, .88);

            backdrop-filter: blur(12px);

            color: #bd93f9;

            font-size: 20px;

            cursor: pointer;

            opacity: 0;
            visibility: hidden;

            transform: translateY(12px);

            box-shadow:
                0 8px 28px rgba(0, 0, 0, .35),
                0 0 16px rgba(189, 147, 249, .08);

            transition:
                opacity .25s ease,
                visibility .25s ease,
                transform .25s ease,
                border-color .25s ease,
                color .25s ease,
                box-shadow .25s ease;
        }

        .jls-top.visible {
            opacity: 1;
            visibility: visible;

            transform: translateY(0);
        }

        .jls-top:hover {
            color: #8be9fd;

            border-color: rgba(139, 233, 253, .55);

            box-shadow:
                0 8px 28px rgba(0, 0, 0, .35),
                0 0 20px rgba(139, 233, 253, .15);
        }


        @media (max-width: 700px) {
            .jls-cursor-glow {
                display: none;
            }

            .jls-top {
                right: 16px;
                bottom: 16px;
            }
        }


        @media (prefers-reduced-motion: reduce) {
            .jls-reveal {
                opacity: 1;
                transform: none;
                transition: none;
            }
        }
    `;

  document.head.appendChild(style);

  // =========================================================
  // BARRA DE PROGRESSO
  // =========================================================

  const progress = document.createElement("div");

  progress.className = "jls-progress";

  document.body.appendChild(progress);

  const updateProgress = () => {
    const documentHeight =
      document.documentElement.scrollHeight - window.innerHeight;

    if (documentHeight <= 0) {
      progress.style.width = "100%";
      return;
    }

    const percentage = (window.scrollY / documentHeight) * 100;

    progress.style.width = `${Math.min(100, percentage)}%`;
  };

  window.addEventListener("scroll", updateProgress, { passive: true });

  updateProgress();

  // =========================================================
  // MENU LATERAL
  // =========================================================

  const sections = [...document.querySelectorAll("section[id]")];

  const navLinks = [...document.querySelectorAll('nav a[href^="#"]')];

  if (sections.length && navLinks.length) {
    const sectionObserver = new IntersectionObserver(
      (entries) => {
        const visible = entries
          .filter((entry) => entry.isIntersecting)
          .sort((a, b) => b.intersectionRatio - a.intersectionRatio);

        if (!visible.length) return;

        const id = visible[0].target.id;

        navLinks.forEach((link) => {
          const target = link.getAttribute("href")?.replace("#", "");

          link.classList.toggle("jls-active", target === id);
        });
      },
      {
        rootMargin: "-20% 0px -65% 0px",

        threshold: [0, 0.1, 0.25, 0.5],
      },
    );

    sections.forEach((section) => sectionObserver.observe(section));
  }

  // =========================================================
  // NAVEGAÇÃO SUAVE
  // =========================================================

  navLinks.forEach((link) => {
    link.addEventListener("click", (event) => {
      const href = link.getAttribute("href");

      if (!href || !href.startsWith("#")) {
        return;
      }

      const target = document.querySelector(href);

      if (!target) return;

      event.preventDefault();

      target.scrollIntoView({
        behavior: reduceMotion ? "auto" : "smooth",

        block: "start",
      });

      history.replaceState(null, "", href);
    });
  });

  // =========================================================
  // COPIAR CÓDIGO
  // =========================================================

  const codeCards = document.querySelectorAll(".code-card");

  codeCards.forEach((card) => {
    const header = card.querySelector(".code-head");

    const code = card.querySelector("pre code");

    if (!header || !code) return;

    const button = document.createElement("button");

    button.className = "jls-copy";

    button.type = "button";

    button.textContent = "COPIAR";

    header.appendChild(button);

    button.addEventListener("click", async () => {
      const text = code.textContent ?? "";

      try {
        await navigator.clipboard.writeText(text);
      } catch {
        const textarea = document.createElement("textarea");

        textarea.value = text;

        textarea.style.position = "fixed";

        textarea.style.opacity = "0";

        document.body.appendChild(textarea);

        textarea.select();

        document.execCommand("copy");

        textarea.remove();
      }

      button.textContent = "COPIADO";

      button.classList.add("copied");

      setTimeout(() => {
        button.textContent = "COPIAR";

        button.classList.remove("copied");
      }, 1700);
    });
  });

  // =========================================================
  // REVEAL DAS SEÇÕES
  // =========================================================

  if (!reduceMotion) {
    const revealElements = document.querySelectorAll(
      "section, .stat, .code-card",
    );

    revealElements.forEach((element) => {
      element.classList.add("jls-reveal");
    });

    const revealObserver = new IntersectionObserver(
      (entries) => {
        entries.forEach((entry) => {
          if (!entry.isIntersecting) {
            return;
          }

          entry.target.classList.add("jls-visible");

          revealObserver.unobserve(entry.target);
        });
      },
      {
        threshold: 0.08,
      },
    );

    revealElements.forEach((element) => revealObserver.observe(element));
  }

  // =========================================================
  // BRILHO SEGUINDO O MOUSE
  // =========================================================

  if (!reduceMotion && window.matchMedia("(pointer: fine)").matches) {
    const glow = document.createElement("div");

    glow.className = "jls-cursor-glow";

    document.body.appendChild(glow);

    let mouseX = window.innerWidth / 2;

    let mouseY = window.innerHeight / 2;

    let currentX = mouseX;

    let currentY = mouseY;

    document.addEventListener(
      "pointermove",
      (event) => {
        mouseX = event.clientX;

        mouseY = event.clientY;
      },
      { passive: true },
    );

    const animateGlow = () => {
      currentX += (mouseX - currentX) * 0.09;

      currentY += (mouseY - currentY) * 0.09;

      glow.style.left = `${currentX}px`;

      glow.style.top = `${currentY}px`;

      requestAnimationFrame(animateGlow);
    };

    animateGlow();
  }

  // =========================================================
  // BOTÃO VOLTAR AO TOPO
  // =========================================================

  const topButton = document.createElement("button");

  topButton.className = "jls-top";

  topButton.type = "button";

  topButton.innerHTML = "↑";

  topButton.setAttribute("aria-label", "Voltar ao topo");

  document.body.appendChild(topButton);

  const updateTopButton = () => {
    topButton.classList.toggle("visible", window.scrollY > 500);
  };

  window.addEventListener("scroll", updateTopButton, { passive: true });

  updateTopButton();

  topButton.addEventListener("click", () => {
    window.scrollTo({
      top: 0,

      behavior: reduceMotion ? "auto" : "smooth",
    });
  });

  // =========================================================
  // EFEITO NOS CODE CARDS
  // =========================================================

  if (!reduceMotion && window.matchMedia("(pointer: fine)").matches) {
    codeCards.forEach((card) => {
      card.addEventListener("pointermove", (event) => {
        const rect = card.getBoundingClientRect();

        const x = event.clientX - rect.left;

        const y = event.clientY - rect.top;

        const px = x / rect.width;

        const py = y / rect.height;

        const rotateX = (0.5 - py) * 1.2;

        const rotateY = (px - 0.5) * 1.2;

        card.style.transform = `
                        perspective(900px)
                        translateY(-2px)
                        rotateX(${rotateX}deg)
                        rotateY(${rotateY}deg)
                        `;
      });

      card.addEventListener("pointerleave", () => {
        card.style.transform = "";
      });
    });
  }

  // =========================================================
  // ANO AUTOMÁTICO NO FOOTER
  // =========================================================

  const footer = document.querySelector(".footer");

  if (footer) {
    const year = new Date().getFullYear();

    if (!footer.textContent.includes(String(year))) {
      footer.innerHTML += `<br><small>© ${year} JLScript</small>`;
    }
  }
});
