SCB->VTOR=0x800AC00;

  while (1)
  {

HAL_GPIO_TogglePin(GPIOC, GPIO_PIN_13);
HAL_Delay(1000);

  }
