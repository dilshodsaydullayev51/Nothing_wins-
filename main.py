import random
from kivy.app import App
from kivy.uix.boxlayout import BoxLayout
from kivy.uix.gridlayout import GridLayout
from kivy.uix.button import Button
from kivy.uix.label import Label
from kivy.clock import Clock


class ClashMiniLayout(BoxLayout):
    def __init__(self, **kwargs):
        super().__init__(orientation="vertical", padding=15, spacing=12, **kwargs)

        # Resurslar va baza holati
        self.gold = 120
        self.troops = 5
        self.mine_level = 1
        self.barracks_level = 1
        self.trophies = 0

        # Yuqori resurs paneli
        self.top_bar = Label(
            text="",
            font_size="18sp",
            bold=True,
            size_hint=(1, 0.14),
        )
        self.add_widget(self.top_bar)

        # Xabarlar / log oynasi
        self.status_label = Label(
            text="Xush kelibsiz! Bazani rivojlantiring va hujum qiling.",
            font_size="16sp",
            halign="center",
            valign="middle",
            size_hint=(1, 0.18),
        )
        self.status_label.bind(size=self.status_label.setter("text_size"))
        self.add_widget(self.status_label)

        # Baza binolari (2x2 katak)
        grid = GridLayout(cols=2, spacing=10, size_hint=(1, 0.44))

        self.mine_btn = Button(
            text="",
            font_size="16sp",
            halign="center",
            background_color=(0.9, 0.7, 0.1, 1),
        )
        self.mine_btn.bind(on_press=self.upgrade_mine)

        self.barracks_btn = Button(
            text="",
            font_size="16sp",
            halign="center",
            background_color=(0.2, 0.5, 0.9, 1),
        )
        self.barracks_btn.bind(on_press=self.upgrade_barracks)

        self.train_btn = Button(
            text="Barbarian tayyorlash\n(-25 Oltin -> +3 Qo'shin)",
            font_size="16sp",
            halign="center",
            background_color=(0.2, 0.75, 0.4, 1),
        )
        self.train_btn.bind(on_press=self.train_troops)

        self.attack_btn = Button(
            text="Hujum qilish!\n(Dushman bazasi)",
            font_size="16sp",
            halign="center",
            background_color=(0.85, 0.25, 0.25, 1),
        )
        self.attack_btn.bind(on_press=self.attack_enemy)

        grid.add_widget(self.mine_btn)
        grid.add_widget(self.barracks_btn)
        grid.add_widget(self.train_btn)
        grid.add_widget(self.attack_btn)
        self.add_widget(grid)

        self.refresh_ui()
        Clock.schedule_interval(self.produce_resources, 1.0)

    def mine_cost(self):
        return 60 * self.mine_level

    def barracks_cost(self):
        return 80 * self.barracks_level

    def produce_resources(self, dt):
        # Har soniyada oltin ishlab chiqarish
        gold_per_sec = 5 * self.mine_level
        self.gold += gold_per_sec

        # Kazarma darajasiga qarab har 3 soniyada qo'shin qo'shilishi
        if int(Clock.get_boottime()) % 3 == 0:
            self.troops += self.barracks_level

        self.refresh_ui()

    def upgrade_mine(self, instance):
        cost = self.mine_cost()
        if self.gold >= cost:
            self.gold -= cost
            self.mine_level += 1
            self.status_label.text = f"Oltin koni {self.mine_level}-darajaga ko'tarildi!"
        else:
            self.status_label.text = f"Oltin yetarli emas! Kerak: {cost}"
        self.refresh_ui()

    def upgrade_barracks(self, instance):
        cost = self.barracks_cost()
        if self.gold >= cost:
            self.gold -= cost
            self.barracks_level += 1
            self.status_label.text = f"Kazarma {self.barracks_level}-darajaga ko'tarildi!"
        else:
            self.status_label.text = f"Oltin yetarli emas! Kerak: {cost}"
        self.refresh_ui()

    def train_troops(self, instance):
        cost = 25
        if self.gold >= cost:
            self.gold -= cost
            gained = 2 + self.barracks_level
            self.troops += gained
            self.status_label.text = f"+{gained} ta qo'shin tayyorlandi!"
        else:
            self.status_label.text = "Qo'shin tayyorlash uchun 25 oltin kerak!"
        self.refresh_ui()

    def attack_enemy(self, instance):
        if self.troops <= 0:
            self.status_label.text = "Hujum qilish uchun qo'shiningiz yo'q!"
            return

        enemy_power = random.randint(4, 18 + self.trophies // 2)
        my_power = self.troops + (self.barracks_level * 2)

        if my_power >= enemy_power:
            loot = random.randint(40, 90) + (self.trophies * 2)
            lost = max(1, int(self.troops * 0.35))
            self.troops = max(0, self.troops - lost)
            self.gold += loot
            self.trophies += 10
            self.status_label.text = (
                f"G'alaba! +{loot} oltin va +10 kubok. "
                f"Yo'qotish: {lost} qo'shin (Dushman kuchi: {enemy_power})."
            )
        else:
            lost = max(1, int(self.troops * 0.7))
            self.troops = max(0, self.troops - lost)
            self.trophies = max(0, self.trophies - 5)
            self.status_label.text = (
                f"Mag'lubiyat! Dushman kuchi {enemy_power} edi. "
                f"{lost} ta qo'shin boy berildi."
            )

        self.refresh_ui()

    def refresh_ui(self):
        self.top_bar.text = (
            f"Oltin: {self.gold} (+{5 * self.mine_level}/s)  |  "
            f"Qo'shin: {self.troops}  |  Kubok: {self.trophies}"
        )
        self.mine_btn.text = (
            f"Oltin koni (Lv.{self.mine_level})\n"
            f"Yangilash: {self.mine_cost()} oltin"
        )
        self.barracks_btn.text = (
            f"Kazarma (Lv.{self.barracks_level})\n"
            f"Yangilash: {self.barracks_cost()} oltin"
        )


class ClashMiniApp(App):
    def build(self):
        self.title = "Clash Mini Strategy"
        return ClashMiniLayout()


if __name__ == "__main__":
    ClashMiniApp().run()
